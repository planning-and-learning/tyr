// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/landmarks.hpp"

#include "heuristics/ground/rpg.hpp"
#include "heuristics/lifted/rpg.hpp"
#include "heuristics/rpg.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/formalism/insert_row.hpp"
#include "tyr/planning/handles.hpp"

#include <algorithm>
#include <concepts>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <urd/elements/copy.hpp>
#include <urd/graph_types.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
// NOLINTBEGIN(misc-use-internal-linkage): as in lmcut.cpp
namespace landmarks_details
{

/// The landmarks LM(f) of every fact f the relaxed evaluation reaches: {f} for a fact of the state, and otherwise f and what all of its
/// achievers need, an achiever needing the landmarks of each of its preconditions. The evaluation runs to the fixpoint: a missing
/// achiever would make facts landmarks that are none.
template<TaskKind Kind>
struct LandmarkEvaluator : detail::AchieverEvaluator<LandmarkEvaluator<Kind>, Kind>
{
    using Base = detail::AchieverEvaluator<LandmarkEvaluator<Kind>, Kind>;
    template<formalism::FactKind F>
    using Row = formalism::PredicateRowView<F>;
    using Fact = std::variant<Row<formalism::FluentTag>, Row<formalism::DerivedTag>>;
    using FactKey = std::variant<formalism::PredicateRowKey<formalism::FluentTag>, formalism::PredicateRowKey<formalism::DerivedTag>>;
    /// Sorted; none stands for all facts.
    using Landmarks = std::optional<urd::Sequence<FactKey>>;

    static constexpr std::string_view algorithm_name = "compute_fact_landmarks";
    static constexpr bool handles_temporal = false;

    LandmarkEvaluator(TaskPtr<Kind> task, bool positive_normal_form) :
        LandmarkEvaluator(std::make_shared<detail::RPGDefinition<Kind>>(std::move(task), CostMode::UNIT, std::same_as<Kind, LiftedTag>, positive_normal_form))
    {
    }

    explicit LandmarkEvaluator(const std::shared_ptr<detail::RPGDefinition<Kind>>& definition) : Base(definition), m_task(definition->task)
    {
        const auto& negation = definition->rpg_program.negation();
        if (!negation)
            return;
        const auto& repository = definition->rpg_program.datalog_program().program().context();
        const auto add = [&]<formalism::FactKind F>(const datalog::Complements<F>& complements)
        {
            for (const auto& [atom, complement] : complements)
                m_complemented.get(F {}).emplace(urd::resolve(complement, repository).row().index(), urd::resolve(atom, repository));
        };
        add(negation->fluent_complements);
        add(negation->derived_complements);
    }

    std::optional<FactLandmarkGraph> compute(const ExtendedStateBuilderView<Kind>& state)
    {
        if (this->evaluate(state) == std::numeric_limits<ygg::float_t>::infinity())
            return std::nullopt;
        // By cost, almost every fact comes after the preconditions of its cheapest achiever, so that few passes suffice.
        auto facts = urd::Sequence<std::pair<datalog::Cost, Fact>> {};
        this->workspace().facts.fact_sets.for_each(
            [&](const auto& fact_set)
            {
                for (const auto fact : datalog::rows(fact_set))
                    facts.emplace_back(this->predicate_cost(fact), fact);
            });
        std::ranges::stable_sort(facts, {}, [](const auto& entry) { return entry.first; });
        for (auto changed = true; changed;)
        {
            changed = false;
            for (const auto& [cost, fact] : facts)
                changed |= std::visit([&](const auto row) { return update(row); }, fact);
        }
        auto landmarks = Landmarks { std::in_place };
        this->for_each_goal_fact([&](const auto goal) { landmarks = unite(landmarks, m_landmarks[goal.index()]); });

        auto graph = GraphBuilder {};
        for (const auto& [cost, fact] : facts)
            std::visit(
                [&](const auto row)
                {
                    if (contains(landmarks, row.index()) && !is_auxiliary(row))
                        graph.add_vertex(row.index(), literal_of(row));
                },
                fact);
        for (const auto& [cost, fact] : facts)
            std::visit(
                [&](const auto row)
                {
                    if (!graph.vertices.contains(row.index()) || !this->witness_of(row))
                        return;
                    if (const auto preconditions = direct_preconditions(row, row.index()))
                        for (const auto& precondition : *preconditions)
                            graph.add_edge(precondition, row.index());
                },
                fact);
        return graph.build();
    }

private:
    struct GraphBuilder
    {
        using Edge = std::pair<ygg::uint_t, ygg::uint_t>;

        urd::Map<FactKey, ygg::uint_t> vertices;
        urd::Sequence<FactLandmark> literals;
        urd::Sequence<Edge> edges;

        void add_vertex(FactKey fact, FactLandmark literal)
        {
            vertices.emplace(fact, static_cast<ygg::uint_t>(literals.size()));
            literals.push_back(literal);
        }

        void add_edge(FactKey source, FactKey target) { edges.emplace_back(vertices.at(source), vertices.at(target)); }

        [[nodiscard]] FactLandmarkGraph build() const
        { return FactLandmarkGraph(urd::graph_data<Edge, FactLandmark> { literals.size(), edges, {}, literals }); }
    };

    /// Applies the equation of the fact's landmarks; whether that changed them.
    template<formalism::FactKind F>
    bool update(Row<F> fact)
    {
        auto result = Landmarks {};
        if (!this->witness_of(fact))
            result.emplace();
        this->for_each_achiever(
            fact,
            [&](const auto& achiever)
            {
                auto needed = Landmarks { std::in_place };
                this->for_each_witness_precondition(achiever, [&](const auto precondition) { needed = unite(needed, m_landmarks[precondition.index()]); });
                result = intersect(result, needed);
            });
        result = unite(result, Landmarks { std::in_place, { FactKey(fact.index()) } });
        return std::exchange(m_landmarks[fact.index()], result) != result;
    }

    /// The preconditions that all achievers of the fact have in common that do not need the landmark. An auxiliary fact stands for
    /// the preconditions of its own achievers.
    template<formalism::FactKind F>
    Landmarks direct_preconditions(Row<F> fact, FactKey landmark)
    {
        auto result = Landmarks {};
        this->for_each_achiever(fact,
                                [&](const auto& achiever)
                                {
                                    auto needed = Landmarks { std::in_place };
                                    this->for_each_witness_precondition(achiever,
                                                                        [&](const auto precondition)
                                                                        {
                                                                            if (contains(m_landmarks[precondition.index()], landmark))
                                                                                needed.reset();
                                                                            else if (is_auxiliary(precondition))
                                                                                needed = unite(needed, direct_preconditions(precondition, landmark));
                                                                            else
                                                                                needed = unite(needed,
                                                                                               Landmarks { std::in_place, { FactKey(precondition.index()) } });
                                                                        });
                                    result = intersect(result, needed);
                                });
        return result;
    }

    /// Whether the fact is of the relaxed program only: of a projection of a split rule, or of an axiom that fails.
    template<formalism::FactKind F>
    [[nodiscard]] bool is_auxiliary(Row<F> fact) const
    {
        if constexpr (std::same_as<F, formalism::FluentTag>)
            return false;
        else
            return !m_complemented.get(F {}).contains(fact.index()) && !is_task_predicate(fact.relation());
    }

    [[nodiscard]] bool is_task_predicate(formalism::PredicateView<formalism::DerivedTag> predicate) const
    {
        const auto is_it = [&](const auto other) { return other.index() == predicate.index(); };
        const auto task = m_task->task();
        return std::ranges::any_of(task.domain().predicates(formalism::DerivedTag {}), is_it) || std::ranges::any_of(task.derived_predicates(), is_it);
    }

    static bool contains(const Landmarks& landmarks, FactKey fact) { return !landmarks || std::ranges::binary_search(*landmarks, fact); }

    static Landmarks unite(const Landmarks& lhs, const Landmarks& rhs)
    {
        if (!lhs || !rhs)
            return std::nullopt;
        auto result = Landmarks { std::in_place };
        std::ranges::set_union(*lhs, *rhs, std::back_inserter(*result));
        return result;
    }

    static Landmarks intersect(const Landmarks& lhs, const Landmarks& rhs)
    {
        if (!lhs || !rhs)
            return lhs ? lhs : rhs;
        auto result = Landmarks { std::in_place };
        std::ranges::set_intersection(*lhs, *rhs, std::back_inserter(*result));
        return result;
    }

    /// The literal of the fact in the task's repository: the evaluation's own does not outlive it.
    template<formalism::FactKind F>
    formalism::LiteralView<GroundTag, F> literal_of(Row<F> fact)
    {
        auto& repository = *m_task->repository();
        auto& builder = this->workspace().datalog_builder;
        const auto it = m_complemented.get(F {}).find(fact.index());
        const auto polarity = it == m_complemented.get(F {}).end();
        const auto atom = polarity ? formalism::insert_ground(fact, repository, builder) : urd::copy(it->second, repository, builder);
        return { urd::data<formalism::Literal<GroundTag, F>>(atom.index(), polarity), &repository };
    }

    /// The atom whose negation each complement stands for.
    template<typename F>
    using ComplementedAtoms = urd::Map<formalism::PredicateRowKey<F>, formalism::AtomView<GroundTag, F>>;

    TaskPtr<Kind> m_task;
    datalog::MutableFamily<ComplementedAtoms> m_complemented;
    urd::Map<FactKey, Landmarks> m_landmarks;
};

}  // namespace landmarks_details

// NOLINTEND(misc-use-internal-linkage)

template<TaskKind Kind>
std::optional<FactLandmarkGraph> compute_fact_landmarks(TaskPtr<Kind> task,
                                                        const ExtendedStateBuilderView<Kind>& state,
                                                        bool positive_normal_form,
                                                        std::optional<formalism::ConjunctiveConditionView<GroundTag>> goal)
{
    using Evaluator = landmarks_details::LandmarkEvaluator<Kind>;
    auto evaluator = Evaluator(handled<Evaluator>(std::move(task)), positive_normal_form);
    if (goal)
        evaluator.set_goal(*goal);
    return evaluator.compute(state);
}

template std::optional<FactLandmarkGraph> compute_fact_landmarks(TaskPtr<GroundTag> task,
                                                                 const ExtendedStateBuilderView<GroundTag>& state,
                                                                 bool,
                                                                 std::optional<formalism::ConjunctiveConditionView<GroundTag>>);
template std::optional<FactLandmarkGraph> compute_fact_landmarks(TaskPtr<LiftedTag> task,
                                                                 const ExtendedStateBuilderView<LiftedTag>& state,
                                                                 bool,
                                                                 std::optional<formalism::ConjunctiveConditionView<GroundTag>>);
}
