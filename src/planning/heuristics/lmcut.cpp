// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/heuristics/lmcut.hpp"

#include "ground/rpg.hpp"
#include "lifted/rpg.hpp"
#include "rpg.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/planning/handles.hpp"
#include "tyr/planning/programs/rpg.hpp"

#include <algorithm>
#include <array>
#include <boost/mp11.hpp>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <fmt/format.h>
#include <limits>
#include <memory>
#include <optional>
#include <ranges>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/chrono.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::planning::lmcut_details
{
/// How often the evaluations ran h^max, and the time they spent in it and in the three parts of every cut.
struct LMCutStatistics  // NOLINT(misc-use-internal-linkage): as the types below
{
    std::uint64_t num_evaluations { 0 };
    std::uint64_t num_hmax_runs { 0 };
    std::chrono::nanoseconds hmax_time { 0 };
    std::chrono::nanoseconds goal_zone_time { 0 };
    std::chrono::nanoseconds before_goal_zone_time { 0 };
    std::chrono::nanoseconds cut_time { 0 };
};
}

template<>
struct fmt::formatter<tyr::planning::lmcut_details::LMCutStatistics> : ygg::without_format_spec
{
    static fmt::format_context::iterator format(const tyr::planning::lmcut_details::LMCutStatistics& statistics, fmt::format_context& ctx)
    {
        return fmt::format_to(ctx.out(),
                              "[LMCut] Number of evaluations: {}\n"
                              "[LMCut] Number of hmax runs: {}\n"
                              "[LMCut] Hmax time: {} ms ({} ns)\n"
                              "[LMCut] Goal zone time: {} ms ({} ns)\n"
                              "[LMCut] Before goal zone time: {} ms ({} ns)\n"
                              "[LMCut] Cut time: {} ms ({} ns)",
                              statistics.num_evaluations,
                              statistics.num_hmax_runs,
                              ygg::to_ms(statistics.hmax_time),
                              ygg::to_ns(statistics.hmax_time),
                              ygg::to_ms(statistics.goal_zone_time),
                              ygg::to_ns(statistics.goal_zone_time),
                              ygg::to_ms(statistics.before_goal_zone_time),
                              ygg::to_ns(statistics.before_goal_zone_time),
                              ygg::to_ms(statistics.cut_time),
                              ygg::to_ns(statistics.cut_time));
    }
};

namespace tyr::planning
{
// NOLINTBEGIN(misc-use-internal-linkage): an exported class holds these types, so an anonymous namespace would give it
// a member of internal linkage (g++ -Wsubobject-linkage in a unity batch)
namespace lmcut_details
{

/// LM-cut (Helmert & Domshlak, ICAPS 2009) on the justification graph of the recorded h^max achievers.
///
/// The vertices are the facts, and every achiever is an arc from its precondition choice, the first body atom of maximal
/// h^max cost, to its head, weighted by the achiever's residual cost. A round seeds the goal zone with the first goal fact of
/// maximal cost and closes it backwards over the zero-cost arcs; the before-goal zone holds the vertices the state reaches
/// without entering the goal zone; the cut holds every action arc from the before-goal zone into the goal zone. The least
/// residual cost of the cut is added to the value and charged to the cut actions, and the rounds continue until the goal
/// costs nothing.
///
/// The relaxation holds no values of fluent functions (a numeric condition that reads one is taken to hold), so the
/// operators a state reaches are finitely many and every evaluation runs to its fixpoint.
template<TaskKind Kind>
// Its evaluations run to the fixpoint (no termination policy): the cuts require every reachable operator arc.
struct LMCutImplementation : detail::AchieverEvaluator<LMCutImplementation<Kind>, Kind>
{
    using Base = detail::AchieverEvaluator<LMCutImplementation<Kind>, Kind>;
    using ActionBinding = formalism::ActionRowView;
    /// A fact of kind F: a fluent atom, or a derived one (the atom of a split rule's projection, were LM-cut's rules split).
    /// Every structure over the facts is kept per kind, of plain keys.
    template<typename F>
    using Fact = formalism::PredicateRowView<F>;
    /// A fact of any kind.
    using AnyFact = boost::mp11::mp_rename<boost::mp11::mp_transform<Fact, datalog::MutableTags>, std::variant>;
    template<typename F>
    using FactSet = urd::Set<Fact<F>>;
    template<typename F>
    using OptionalFact = std::optional<Fact<F>>;
    static constexpr std::size_t num_kinds = boost::mp11::mp_size<datalog::MutableTags>::value;
    static constexpr std::size_t no_dependent = std::numeric_limits<std::size_t>::max();
    /// The first dependent of a fact in the dependent list of each kind, no_dependent where it has none.
    using FirstDependents = std::array<std::size_t, num_kinds>;
    static constexpr FirstDependents no_dependents = []
    {
        auto result = FirstDependents {};
        result.fill(no_dependent);
        return result;
    }();
    template<typename F>
    using FirstDependentMap = urd::Map<Fact<F>, FirstDependents>;
    /// The dependents of kind F, each with the next one of its fact in this list (the last names itself).
    template<typename F>
    using Dependents = urd::Sequence<std::pair<Fact<F>, std::size_t>>;
    using Witness = datalog::WitnessAnnotation<Kind>;

    /// The arc of an achiever: its residual cost and its source, a fact of one kind, none for a rule without preconditions.
    struct Arc
    {
        datalog::Cost cost { 0 };
        datalog::MutableFamily<OptionalFact> source;

        [[nodiscard]] bool has_source() const
        {
            auto result = false;
            source.for_each([&](const auto& fact) { result = result || fact.has_value(); });
            return result;
        }

        /// Calls `callback` with the source, if any.
        template<typename Callback>
        void visit_source(Callback callback) const
        {
            source.for_each(
                [&](const auto& fact)
                {
                    if (fact)
                        callback(*fact);
                });
        }
    };

    LMCutImplementation(RPGProgramPtr<Kind> program);
    LMCutImplementation(const LMCutImplementation& source);
    LMCutImplementation(LMCutImplementation&&) = delete;
    LMCutImplementation& operator=(const LMCutImplementation&) = delete;
    LMCutImplementation& operator=(LMCutImplementation&&) = delete;
    ~LMCutImplementation() = default;
    template<typename V>
    ygg::float_t evaluate(const V& state);
    fmt::format_context::iterator format_statistics(fmt::format_context& ctx) const;

private:
    Arc arc(const Witness& witness);
    void mark_goal_zone();
    void mark_before_goal_zone();
    void extract_cut();

    /// Calls `callback` with the witness and the arc of each action that achieves a fact of the goal zone at a residual cost.
    template<typename Callback>
    void for_each_goal_zone_arc(Callback callback);

    /// Removes the facts one by one, calling `callback` with each, until none is left; the callback may push others.
    template<typename Callback>
    static void drain(urd::Sequence<AnyFact>& facts, Callback callback)
    {
        while (!facts.empty())
        {
            const auto fact = facts.back();
            facts.pop_back();
            std::visit(callback, fact);
        }
    }

    /// The costs the cuts of this evaluation charged so far.
    urd::Map<ActionBinding, datalog::Cost> m_action_credits;
    /// The zones of the current round. The dependents of a fact are the explored facts with an arc from it, a list per kind:
    /// the fact's first dependent of each kind, and with each dependent the next one of that fact.
    datalog::MutableFamily<FactSet> m_goal_zone;
    datalog::MutableFamily<FactSet> m_before_goal_zone;
    datalog::MutableFamily<FactSet> m_explored;
    datalog::MutableFamily<FirstDependentMap> m_first_dependent;
    datalog::MutableFamily<Dependents> m_dependents;
    urd::Sequence<AnyFact> m_stack;
    urd::Sequence<AnyFact> m_base;
    /// The cut of the current round and its least residual cost.
    datalog::Cost m_cut_cost;
    urd::Set<ActionBinding> m_cut;
    LMCutStatistics m_statistics;
};

template<TaskKind Kind>
LMCutImplementation<Kind>::LMCutImplementation(RPGProgramPtr<Kind> program) : Base(std::move(program)), m_cut_cost(std::numeric_limits<datalog::Cost>::max())
{
}

template<TaskKind Kind>
LMCutImplementation<Kind>::LMCutImplementation(const LMCutImplementation& source) : Base(source), m_cut_cost(std::numeric_limits<datalog::Cost>::max())
{
}

template<TaskKind Kind>
template<typename V>
ygg::float_t LMCutImplementation<Kind>::evaluate(const V& state)
{
    this->begin_state_evaluation();
    auto value = static_cast<datalog::Cost>(0);
    m_action_credits.clear();
    ++m_statistics.num_evaluations;
    while (true)
    {
        const auto hmax = [&]
        {
            const auto stopwatch = ygg::StopwatchScope(m_statistics.hmax_time);
            this->workspace().clear_costs();
            for (const auto& [action_binding, credit] : m_action_credits)
                this->set_action_binding_cost(action_binding, credit);
            return this->evaluate_current_state(state);
        }();
        ++m_statistics.num_hmax_runs;
        if (hmax == std::numeric_limits<ygg::float_t>::infinity())
            return hmax;

        const auto hmax_cost = static_cast<datalog::Cost>(hmax);
        if (hmax_cost == 0)
            return static_cast<ygg::float_t>(value);

        extract_cut();
        if (m_cut.empty())
            return static_cast<ygg::float_t>(value + hmax_cost);

        assert(m_cut_cost > 0 && m_cut_cost != std::numeric_limits<datalog::Cost>::max());

        value += m_cut_cost;
        for (const auto action_binding : m_cut)
            m_action_credits[action_binding] += m_cut_cost;
    }
}

template<TaskKind Kind>
typename LMCutImplementation<Kind>::Arc LMCutImplementation<Kind>::arc(const Witness& witness)
{
    auto arc = Arc {};
    auto body_cost = static_cast<datalog::Cost>(0);
    // The preconditions of every mutable kind, as FF walks them; the first of maximal cost is the source.
    this->for_each_witness_precondition(witness,
                                        [&]<formalism::FactKind F>(const Fact<F> precondition)
                                        {
                                            const auto cost = this->predicate_cost(precondition);
                                            if (!arc.has_source() || cost > body_cost)
                                            {
                                                body_cost = cost;
                                                arc.source.for_each([](auto& fact) { fact.reset(); });
                                                arc.source.get(F {}) = precondition;
                                            }
                                        });
    arc.cost = witness.cost() > body_cost ? witness.cost() - body_cost : static_cast<datalog::Cost>(0);
    return arc;
}

/// The goal zone: the goal's precondition choice, the first goal fact of maximal cost, closed backwards over the zero-cost
/// arcs.
template<TaskKind Kind>
void LMCutImplementation<Kind>::mark_goal_zone()
{
    const auto goal_cost = this->goal_cost();
    auto seeded = false;
    this->for_each_goal_fact(
        [&]<formalism::FactKind F>(const Fact<F> goal)
        {
            if (seeded || this->predicate_cost(goal) != goal_cost)
                return;
            m_goal_zone.get(F {}).insert(goal);
            m_stack.push_back(goal);
            seeded = true;
        });

    drain(m_stack,
          [&](const auto fact)
          {
              this->for_each_achiever(fact,
                                      [&](const Witness& witness)
                                      {
                                          const auto witness_arc = arc(witness);
                                          if (witness_arc.cost != 0)
                                              return;
                                          witness_arc.visit_source(
                                              [&]<formalism::FactKind G>(const Fact<G> source)
                                              {
                                                  if (m_goal_zone.get(G {}).insert(source).second)
                                                      m_stack.push_back(source);
                                              });
                                      });
          });
}

template<TaskKind Kind>
template<typename Callback>
void LMCutImplementation<Kind>::for_each_goal_zone_arc(Callback callback)
{
    m_goal_zone.for_each(
        [&](const auto& zone)
        {
            for (const auto head : zone)
                this->for_each_achiever(head,
                                        [&](const Witness& witness)
                                        {
                                            if (!this->is_action_witness(witness))
                                                return;
                                            const auto witness_arc = arc(witness);
                                            if (witness_arc.cost != 0)
                                                callback(witness, witness_arc);
                                        });
        });
}

/// The before-goal zone: the facts the state reaches without entering the goal zone, among the facts the cut queries. The
/// sources of the action arcs into the goal zone are explored backwards once, recording for each fact the explored facts it
/// has an arc to, and reachability is then propagated forwards from the state facts, so that cycles do not cut it off.
template<TaskKind Kind>
void LMCutImplementation<Kind>::mark_before_goal_zone()
{
    for_each_goal_zone_arc(
        [&](const Witness& /*witness*/, const Arc& witness_arc)
        {
            witness_arc.visit_source(
                [&]<formalism::FactKind G>(const Fact<G> source)
                {
                    if (!m_goal_zone.get(G {}).contains(source))
                        m_stack.push_back(source);
                });
        });

    drain(m_stack,
          [&]<formalism::FactKind F>(const Fact<F> fact)
          {
              if (!m_explored.get(F {}).insert(fact).second)
                  return;
              // Every path of the justification graph starts at a fact of the state.
              if (!this->witness_of(fact))
              {
                  m_base.push_back(fact);
                  return;
              }

              auto has_arc = false;
              this->for_each_achiever(fact,
                                      [&](const Witness& witness)
                                      {
                                          has_arc = true;
                                          const auto witness_arc = arc(witness);
                                          if (!witness_arc.has_source())
                                          {
                                              m_base.push_back(fact);
                                              return;
                                          }
                                          witness_arc.visit_source(
                                              [&]<formalism::FactKind G>(const Fact<G> source)
                                              {
                                                  if (m_goal_zone.get(G {}).contains(source))
                                                      return;
                                                  auto& dependents = m_dependents.get(F {});
                                                  auto& firsts = m_first_dependent.get(G {}).try_emplace(source, no_dependents).first->second;
                                                  auto& first = firsts[boost::mp11::mp_find<datalog::MutableTags, F>::value];
                                                  if (first == no_dependent)
                                                      first = dependents.size();
                                                  dependents.emplace_back(fact, std::exchange(first, dependents.size()));
                                                  m_stack.push_back(source);
                                              });
                                      });
              if (!has_arc)
                  m_base.push_back(fact);
          });

    drain(m_base,
          [&]<formalism::FactKind F>(const Fact<F> fact)
          {
              if (!m_before_goal_zone.get(F {}).insert(fact).second)
                  return;
              const auto& first_dependents = m_first_dependent.get(F {});
              const auto it = first_dependents.find(fact);
              if (it == first_dependents.end())
                  return;
              m_dependents.for_each_tag(
                  [&]<typename G>(G /*kind*/, const auto& dependents)
                  {
                      const auto first = it->second[boost::mp11::mp_find<datalog::MutableTags, G>::value];
                      if (first == no_dependent)
                          return;
                      for (auto dependent = first;; dependent = dependents[dependent].second)
                      {
                          m_base.push_back(dependents[dependent].first);
                          if (dependents[dependent].second == dependent)  // the last names itself
                              break;
                      }
                  });
          });
}

/// The cut: the action arcs of positive cost from the before-goal zone into the goal zone.
template<TaskKind Kind>
void LMCutImplementation<Kind>::extract_cut()
{
    const auto clear_each = [](auto& family) { family.for_each([](auto& member) { member.clear(); }); };
    clear_each(m_goal_zone);
    clear_each(m_before_goal_zone);
    clear_each(m_explored);
    clear_each(m_first_dependent);
    clear_each(m_dependents);
    m_stack.clear();
    m_base.clear();
    m_cut_cost = std::numeric_limits<datalog::Cost>::max();
    m_cut.clear();
    {
        const auto stopwatch = ygg::StopwatchScope(m_statistics.goal_zone_time);
        mark_goal_zone();
    }
    {
        const auto stopwatch = ygg::StopwatchScope(m_statistics.before_goal_zone_time);
        mark_before_goal_zone();
    }

    const auto stopwatch = ygg::StopwatchScope(m_statistics.cut_time);
    for_each_goal_zone_arc(
        [&](const Witness& witness, const Arc& witness_arc)
        {
            auto from_before_goal_zone = true;
            witness_arc.visit_source([&]<formalism::FactKind G>(const Fact<G> source)
                                     { from_before_goal_zone = m_before_goal_zone.get(G {}).contains(source); });
            if (!from_before_goal_zone)
                return;

            m_cut_cost = std::min(m_cut_cost, witness_arc.cost);
            this->for_each_action_binding(witness, [&](const auto action_binding) { m_cut.insert(action_binding); });
        });
}

template<TaskKind Kind>
fmt::format_context::iterator LMCutImplementation<Kind>::format_statistics(fmt::format_context& ctx) const
{
    ctx.advance_to(Base::format_statistics(ctx));
    return fmt::format_to(ctx.out(), "\n{}", m_statistics);
}

}  // namespace lmcut_details

// NOLINTEND(misc-use-internal-linkage)

template<TaskKind Kind>
struct LMCutHeuristic<Kind>::Impl
{
    using Implementation = lmcut_details::LMCutImplementation<Kind>;

    explicit Impl(RPGProgramPtr<Kind> program) : m_implementation(std::move(program)) {}

    Impl(const Impl& source) : m_implementation(source.m_implementation) {}

    Impl(Impl&&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl& operator=(Impl&&) = delete;
    ~Impl() = default;

    [[nodiscard]] const Task<Kind>& task() const noexcept { return m_implementation.task(); }

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) { m_implementation.set_goal(goal); }

    ygg::float_t evaluate(const StateBuilderView<Kind>& state) { return m_implementation.evaluate(state); }

    fmt::format_context::iterator format_statistics(fmt::format_context& ctx) const { return m_implementation.format_statistics(ctx); }

private:
    Implementation m_implementation;
};

template<TaskKind Kind>
LMCutHeuristic<Kind>::LMCutHeuristic(TaskPtr<Kind> task, CostMode cost_mode, bool positive_normal_form) :
    LMCutHeuristic(RPGProgram<Kind>::create(handled<LMCutHeuristic>(std::move(task)), cost_mode, false, positive_normal_form))
{
}

template<TaskKind Kind>
LMCutHeuristic<Kind>::LMCutHeuristic(RPGProgramPtr<Kind> program)
{
    require_handled<LMCutHeuristic, Kind>(program->task()->task());
    if (!program->rule_splitting().source_bindings.empty())
        throw std::invalid_argument("LMCutHeuristic: the program has split rules, whose projections are no actions to cut.");
    m_impl = std::make_unique<Impl>(std::move(program));
}

template<TaskKind Kind>
LMCutHeuristic<Kind>::LMCutHeuristic(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

template<TaskKind Kind>
LMCutHeuristic<Kind>::~LMCutHeuristic() = default;

template<TaskKind Kind>
LMCutHeuristic<Kind>::LMCutHeuristic(LMCutHeuristic&&) noexcept = default;

template<TaskKind Kind>
LMCutHeuristic<Kind>& LMCutHeuristic<Kind>::operator=(LMCutHeuristic&&) noexcept = default;

template<TaskKind Kind>
LMCutHeuristicPtr<Kind> LMCutHeuristic<Kind>::create(TaskPtr<Kind> task, CostMode cost_mode, bool positive_normal_form)
{ return std::make_shared<LMCutHeuristic<Kind>>(std::move(task), cost_mode, positive_normal_form); }

template<TaskKind Kind>
LMCutHeuristicPtr<Kind> LMCutHeuristic<Kind>::create(RPGProgramPtr<Kind> program)
{ return std::make_shared<LMCutHeuristic<Kind>>(std::move(program)); }

template<TaskKind Kind>
const Task<Kind>* LMCutHeuristic<Kind>::task() const noexcept
{ return &m_impl->task(); }

template<TaskKind Kind>
void LMCutHeuristic<Kind>::set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
{ m_impl->set_goal(goal); }

template<TaskKind Kind>
ygg::float_t LMCutHeuristic<Kind>::evaluate(const StateBuilderView<Kind>& state)
{ return m_impl->evaluate(state); }

template<TaskKind Kind>
HeuristicPtr<Kind> LMCutHeuristic<Kind>::make_worker() const
{ return HeuristicPtr<Kind>(new LMCutHeuristic(std::make_unique<Impl>(*m_impl))); }

template<TaskKind Kind>
fmt::format_context::iterator LMCutHeuristic<Kind>::format_statistics(fmt::format_context& ctx) const
{ return m_impl->format_statistics(ctx); }

template class LMCutHeuristic<GroundTag>;
template class LMCutHeuristic<LiftedTag>;

}
