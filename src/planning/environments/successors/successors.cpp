// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/planning/successors/transition_builder.hpp"
#include "tyr/planning/environments/successors/successors.hpp"

#include "tyr/planning/nodes/metric.hpp"
#include "check_repository.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/successors/environment.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/task.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <functional>
#include <memory>
#include <numeric>
#include <optional>
#include <span>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <urd/elements/view.hpp>
#include <utility>
#include <variant>
#include <vector>

namespace tyr::planning
{

namespace
{
template<EnvironmentTag E>
constexpr std::string_view environment_name() noexcept
{
    if constexpr (std::same_as<E, DeterministicTag>)
        return "deterministic";
    else if constexpr (std::same_as<E, NondeterministicTag>)
        return "nondeterministic";
    else if constexpr (std::same_as<E, ProbabilisticTag>)
        return "probabilistic";
    else
        return "general";
}
}

namespace detail
{
namespace
{
/// The fit checks of environment E, made once by its constructor: the services are of one task, and the environment
/// gives that task its exact successors (supports).
template<EnvironmentTag E, TaskKind Kind>
void require(const SuccessorGeneratorPtr<Kind>& generator, const StateRepositoryPtr<Kind>& repository, const AxiomEvaluatorPtr<Kind>& axiom_evaluator)
{
    if (!generator || !repository || !axiom_evaluator)
        throw std::invalid_argument(
            fmt::format("Environment: the {} environment is made from a successor generator, a state repository and an axiom evaluator.",
                        environment_name<E>()));
    if (repository->task() != generator->task() || axiom_evaluator->task() != generator->task())
        throw std::invalid_argument(
            fmt::format("Environment: the {} environment's successor generator, state repository and axiom evaluator are not of one task.",
                        environment_name<E>()));
    const auto task = generator->task()->task();
    if (!supports<E, Kind>(task))
    {
        const auto oneof = formalism::has_oneof(task);
        const auto probabilistic = formalism::is_probabilistic(task);
        throw std::invalid_argument(fmt::format("Environment: the {} environment does not give this task its successors: it has {}{}{} effects.",
                                                environment_name<E>(),
                                                oneof ? "oneof" : "",
                                                oneof && probabilistic ? " and " : "",
                                                probabilistic ? "probabilistic" : ""));
    }
}
}

namespace
{
/// Calls `visit(label)` with each transition the node of `actions` offers that their filter lets through, labels only
/// (nothing is generated; false stops): its applicable action bindings (an instantaneous action applied, a durative one
/// started), then, in a temporal task and unless the filter names an action, the end of each open action and the next
/// timed initial literals (whether those can happen is decided when they are generated). Whether every transition was
/// visited.
template<TaskKind Kind, typename Visit>
bool for_each_label(SuccessorGenerator<Kind>& generator, const ApplicableActions<Kind>& actions, const Visit& visit)
{
    const auto& node = actions.node();
    const auto& filter = actions.filter();
    const auto& repository = node.context();
    const auto temporal = formalism::is_temporal(generator.task()->task());
    // Each label built in one builder of the node's repository's (the records of its kinds kept from label to label).
    auto built = ygg::formalism::checkout<TransitionVariant>(repository.builders());
    const auto label = TransitionLabel<Kind>(built.get(), &repository);
    // Passed by reference (std::ref): a std::function of the lambda itself would allocate for its captures.
    const auto offer = [&](ActionBindingView<Kind> binding)
    {
        build_action_transition(*built, repository.builders(), binding);
        return visit(label);
    };
    if (!generator.for_each_applicable_action_binding(actions, std::ref(offer)))
        return false;
    if (!temporal || filter.action.has_value())
        return true;

    const auto state = node.state().unpack();
    const auto& open_actions = urd::record(state.timeline()).open;
    for (std::uint32_t open = 0; open < open_actions.size(); ++open)
    {
        build_end_transition(*built, repository.builders(), urd::resolve(open_actions[open].action, *generator.task()->repository()), open);
        if (!visit(label))
            return false;
    }
    build_timed_literal_transition(*built, repository.builders());
    return visit(label);
}

/// Calls `expand(actions, label)` with each transition of `node` the options let through (`actions`: the node's applicable
/// actions, evaluated once for all), in the order they are found, or, where the options arrange them, in the order
/// `arrange` leaves (those it keeps). False from `expand` stops; whether the enumeration ran to its end.
template<TaskKind Kind, typename Expand>
bool enumerate(SuccessorGenerator<Kind>& generator, const NodeBuilderView<Kind>& node, const SuccessorOptions<Kind>& options, const Expand& expand)
{
    const auto actions = generator.applicable_actions(node, options);
    if (!options.arrange)
        return for_each_label(generator, actions, [&](const TransitionLabel<Kind>& label) { return expand(actions, label); });

    // The labels kept (copies of the transitions offered), their views, and their order, drawn from the node's
    // repository's buffers.
    const auto& repository = node.context();
    auto& buffers = repository.buffers();
    auto kept = buffers.template draw<urd::Store<urd::sequence<urd::builder<TransitionVariant, StateRepository<Kind>>>>>();
    const auto keep = [&](const TransitionLabel<Kind>& label)
    {
        kept->push_back(urd::record(label));
        return true;
    };
    if (!for_each_label(generator, actions, keep))
        return false;

    auto labels = buffers.template draw<std::vector<TransitionLabel<Kind>>>();
    for (const auto& transition : *kept)
        labels->push_back(TransitionLabel<Kind>(&transition, &repository));
    auto order = buffers.template draw<std::vector<std::size_t>>();
    order->resize(labels->size());
    std::iota(order->begin(), order->end(), std::size_t { 0 });
    options.arrange(std::span<const TransitionLabel<Kind>>(*labels), *order);
    for (const auto position : *order)
    {
        if (options.stop && options.stop())
            return false;
        if (!expand(actions, labels->at(position)))
            return false;
    }
    return true;
}

/// Whether `outcome`, its state closed under the axioms (a builder of `repository`), is valid: every open durative
/// action's over-all condition holds in it. Marks it failed otherwise.
template<TaskKind Kind, typename Outcome>
bool check_over_all(SuccessorGenerator<Kind>& generator, const StateRepository<Kind>& repository, Outcome& outcome)
{
    if (!generator.applicable(urd::resolve(urd::built(urd::built(outcome.node).state), repository)))
    {
        outcome.failed = true;
        return false;
    }
    return true;
}

/// The environment of a successor where nature acts.
template<typename S>
struct environment_of;

template<NatureEnvironment E, TaskKind Kind>
struct environment_of<SuccessorBuilder<E, Kind>>
{
    using type = E;
};

/// Calls `visit` with each outcome of `successor` (a general successor's are its distributions') that did not fail: the
/// builders generating it made (built).
template<NatureEnvironment E, TaskKind Kind, typename Visit>
void for_each_outcome(urd::builder<Successor<E, Kind>, StateRepository<Kind>>& successor, Visit visit)
{
    if constexpr (std::same_as<E, GeneralTag>)
    {
        for (auto& distribution : successor.distributions)
            for (auto& outcome : urd::built(distribution).outcomes)
                if (!urd::built(outcome).failed)
                    visit(urd::built(outcome));
    }
    else
    {
        for (auto& outcome : successor.outcomes)
            if (!urd::built(outcome).failed)
                visit(urd::built(outcome));
    }
}

}

namespace
{
/// Writes into `out` the successor of the node of `actions` by applying or starting `binding` in environment E; whether
/// the transition can happen. `recorder` (none, or one ScheduleRecorder: a deterministic one's) records its happening.
template<EnvironmentTag E, TaskKind Kind, formalism::ActionRowViewConcept Binding, typename... Recorder>
bool write_action(const ApplicableActions<Kind>& actions, Binding binding, SuccessorGenerator<Kind>& generator, SuccessorBuilder<E, Kind>& out, Recorder&... recorder)
{
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        return generator.generate_successor(actions, binding, out, recorder...);
    }
    else
    {
        static_assert(sizeof...(Recorder) == 0, "successor: only a deterministic successor is recorded.");
        generator.template generate_successor<E>(actions, binding, out.builder);
        return has_outcomes(out.builder);
    }
}

/// Writes into `out` the successor of `node` by ending the open action at position `open` in environment E; whether it can
/// happen.
template<EnvironmentTag E, TaskKind Kind, typename... Recorder>
bool write_end(const NodeBuilderView<Kind>& node, std::uint32_t open, SuccessorGenerator<Kind>& generator, SuccessorBuilder<E, Kind>& out, Recorder&... recorder)
{
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        return generator.generate_end_successor(node, open, out, recorder...);
    }
    else
    {
        static_assert(sizeof...(Recorder) == 0, "successor: only a deterministic successor is recorded.");
        generator.template generate_end_successor<E>(node, open, out.builder);
        return has_outcomes(out.builder);
    }
}

/// Writes into `out` the successor of `node` by the next timed initial literals in environment E; whether it can happen.
template<EnvironmentTag E, TaskKind Kind, typename... Recorder>
bool write_timed_literals(const NodeBuilderView<Kind>& node, SuccessorGenerator<Kind>& generator, SuccessorBuilder<E, Kind>& out, Recorder&... recorder)
{
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        return generator.generate_timed_literal_successor(node, out, recorder...);
    }
    else
    {
        static_assert(sizeof...(Recorder) == 0, "successor: only a deterministic successor is recorded.");
        generator.template generate_timed_literal_successor<E>(node, out.builder);
        return has_outcomes(out.builder);
    }
}

/// The initial distribution is no node's transition.
[[noreturn]] inline void initial_follows_no_node()
{ throw std::invalid_argument("successor: the initial distribution follows no node (Environment::initial_successor)."); }

/// Writes into `out` the successor of `node` by `binding` alone: the applicable actions of its schema evaluated for it.
template<EnvironmentTag E, TaskKind Kind, formalism::ActionRowViewConcept Binding, typename... Recorder>
bool write_action(const NodeBuilderView<Kind>& node, Binding binding, SuccessorGenerator<Kind>& generator, SuccessorBuilder<E, Kind>& out, Recorder&... recorder)
{
    const auto actions = generator.applicable_actions(node, ActionBindingFilter<Kind> { .action = action_of(binding), .accept = {}, .stop = {} });
    return write_action<E>(actions, binding, generator, out, recorder...);
}

/// The node a transition is written from: that of the applicable actions it was offered with, or the node itself.
template<TaskKind Kind>
const NodeBuilderView<Kind>& node_of(const ApplicableActions<Kind>& actions)
{ return actions.node(); }

template<TaskKind Kind>
const NodeBuilderView<Kind>& node_of(const NodeBuilderView<Kind>& node)
{ return node; }

/// Writes into `out` the successor by `transition` (any reading of one: stored, or a label) from `where` (the applicable
/// actions it was offered with, or a node) in environment E; whether it can happen. An action's binding is read as it
/// is held: an interned row (through the task's repository, which the state repository nests), or a label's own row.
template<EnvironmentTag E, TaskKind Kind, typename Where, typename Reading, typename... Recorder>
bool write(const Where& where, const Reading& transition, SuccessorGenerator<Kind>& generator, SuccessorBuilder<E, Kind>& out, Recorder&... recorder)
{
    return visit_transition(transition,
                            [&]<typename V>(const V& view) -> bool
                            {
                                using T = typename urd::view_kind<V>::type;
                                if constexpr (std::same_as<T, ActionTransition>)
                                {
                                    // A stored transition's binding by its key (an interned row, through the task's repository); a
                                    // label's in the form it holds it: an interned row, or one built of its own.
                                    if constexpr (urd::Indexed<V>)
                                        return write_action<E>(where, urd::resolve(view.binding().index(), *generator.task()->repository()), generator, out, recorder...);
                                    else
                                        return urd::visit_view(view.binding(),
                                                               [&]<typename R>(const R& row) -> bool
                                                               {
                                                                   if constexpr (std::same_as<R, formalism::ActionRowView> || std::same_as<R, formalism::ActionRowBuilderView>)
                                                                       return write_action<E>(where, row, generator, out, recorder...);
                                                                   else
                                                                       throw std::invalid_argument("successor: a label's binding is an interned row or one built, "
                                                                                                   "not a record held of its own.");
                                                               });
                                }
                                else if constexpr (std::same_as<T, EndTransition>)
                                    return write_end<E>(node_of<Kind>(where), view.open(), generator, out, recorder...);
                                else if constexpr (std::same_as<T, TimedLiteralTransition>)
                                    return write_timed_literals<E>(node_of<Kind>(where), generator, out, recorder...);
                                else
                                    initial_follows_no_node();
                            });
}

/// The successor of `node` by `transition` in environment E, written into a new successor (a deterministic one's state a
/// builder of `repository`'s pool, its parent the node's state, its label `transition`); `recorder` (none, or one
/// ScheduleRecorder) records its happening.
template<EnvironmentTag E, TaskKind Kind, typename Transition, typename... Recorder>
SuccessorBuilder<E, Kind> successor(SuccessorGenerator<Kind>& generator,
                                    const NodeBuilderView<Kind>& node,
                                    const Transition& transition,
                                    StateRepository<Kind>& repository,
                                    Recorder&... recorder);

/// A labeled node's label: a stored one (a label of the labeled node's own is stored first: StateRepository::insert).
template<EnvironmentTag E, TaskKind Kind, typename... Recorder>
SuccessorBuilder<E, Kind> successor(SuccessorGenerator<Kind>& generator,
                                    const NodeBuilderView<Kind>& node,
                                    const TransitionVariantChildView<Kind>& transition,
                                    StateRepository<Kind>& repository,
                                    Recorder&... recorder)
{
    if (!std::holds_alternative<TransitionVariantView<Kind>>(transition.form()))
        throw std::invalid_argument("successor: the transition is a labeled node's own, not stored: insert it first (StateRepository::insert).");
    return successor<E, Kind, TransitionVariantView<Kind>>(generator, node, std::get<TransitionVariantView<Kind>>(transition.form()), repository, recorder...);
}

template<EnvironmentTag E, TaskKind Kind, typename Transition, typename... Recorder>
SuccessorBuilder<E, Kind> successor(SuccessorGenerator<Kind>& generator,
                                    const NodeBuilderView<Kind>& node,
                                    const Transition& transition,
                                    StateRepository<Kind>& repository,
                                    Recorder&... recorder)
{
    check_repository(repository, node);
    auto out = SuccessorBuilder<E, Kind> {};
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        out.state = repository.state_builder();
        out.state_repository = &repository;
        out.parent = node.state().unpack();
        if constexpr (std::same_as<Transition, TransitionLabel<Kind>>)
            out.label = transition;
        else
            out.label = transition.index();
    }
    else
    {
        out.state_repository = &repository;
    }
    const auto happens = write<E>(node, transition, generator, out, recorder...);
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        if (!happens)
            out.state = nullptr;
    }
    return out;
}

/// Calls `callback` with the successor of each transition of `node` that `options` let through and that can happen.
template<EnvironmentTag E, TaskKind Kind>
bool for_each_successor(SuccessorGenerator<Kind>& generator,
                        const NodeBuilderView<Kind>& node,
                        const std::function<bool(SuccessorBuilder<E, Kind>&)>& callback,
                        const SuccessorOptions<Kind>& options)
{
    const auto& repository = node.context();
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        // One successor reused across the transitions (a callback that took its state gets a fresh one next), its changes'
        // buffers a delta drawn from the repository's buffers (its capacity kept across calls); its parent the node's
        // state, unpacked once.
        auto written = SuccessorBuilder<DeterministicTag, Kind> {};
        auto delta = repository.buffers().template draw<StateDelta>();
        std::swap(written.delta, *delta);
        const auto parent = node.state().unpack();
        const auto expand = [&](const ApplicableActions<Kind>& actions, const TransitionLabel<Kind>& transition)
        {
            if (written.state == nullptr)
                written.state = repository.state_builder();
            written.state_repository = &repository;
            written.parent = parent;
            written.label = transition;
            written.closed = false;
            return !write<E>(actions, transition, generator, written) || callback(written);
        };
        const auto exhausted = enumerate(generator, node, options, expand);
        std::swap(written.delta, *delta);
        return exhausted;
    }
    else
    {
        // One of the node's repository's builders, reused across its successors (swapped into the successor and back:
        // to its pool when this returns).
        auto pooled = ygg::formalism::checkout<Successor<E, Kind>>(repository.builders());
        auto written = SuccessorBuilder<E, Kind> {};
        std::swap(written.builder, *pooled);
        written.state_repository = &repository;
        const auto expand = [&](const ApplicableActions<Kind>& actions, const TransitionLabel<Kind>& transition)
        {
            written.closed = false;
            return !write<E>(actions, transition, generator, written) || callback(written);
        };
        const auto exhausted = enumerate(generator, node, options, expand);
        std::swap(written.builder, *pooled);
        return exhausted;
    }
}

/// The successors of `node` where nature acts, every step at once.
template<NatureEnvironment E, TaskKind Kind>
std::vector<OwnedSuccessorBuilderView<E, Kind>> successors(SuccessorGenerator<Kind>& generator,
                                                           const NodeBuilderView<Kind>& node,
                                                           StateRepository<Kind>& repository,
                                                           AxiomEvaluator<Kind>& axiom_evaluator,
                                                           bool insert)
{
    check_repository(repository, node);
    auto result = std::vector<OwnedSuccessorBuilderView<E, Kind>> {};
    const auto expand = [&](SuccessorBuilder<E, Kind>& successor)
    {
        if (insert)
            repository.find(successor);
        axiom_evaluator.extend(successor);
        if (!generator.applicable(successor))
            return true;
        if (insert)
            result.emplace_back(repository.insert(successor).builder, &repository);
        else
            result.emplace_back(urd::take(successor.builder), &repository);
        return true;
    };
    for_each_successor<E>(generator, node, std::function<bool(SuccessorBuilder<E, Kind>&)>(std::cref(expand)), SuccessorOptions<Kind> {});
    return result;
}
}

}

namespace detail
{
namespace
{
/// Calls `visit` with each state of `successor` (a builder of its repository): a deterministic one's state, or the states
/// of the outcomes that did not fail.
template<TaskKind Kind, GeneratedSuccessor<Kind> S, typename Visit>
void for_each_state(S& successor, Visit visit)
{
    if constexpr (std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>>)
    {
        if (successor.state == nullptr)
            throw std::invalid_argument("successors: the successor was consumed: insert or node made its node.");
        visit(*successor.state);
    }
    else
    {
        detail::for_each_outcome<typename detail::environment_of<S>::type, Kind>(successor.builder,
                                                                                 [&](auto& outcome) { visit(urd::built(urd::built(outcome.node).state)); });
    }
}

/// `successor`, its states closed under the axioms (std::logic_error otherwise: AxiomEvaluator::extend, or found
/// registered).
template<typename S>
void require_closed(const S& successor, std::string_view step)
{
    if (!successor.closed)
        throw std::logic_error(fmt::format("{}: the successor is not closed under the axioms (AxiomEvaluator::extend).", step));
}
}
}

template<TaskKind Kind>
template<GeneratedSuccessor<Kind> S>
void AxiomEvaluator<Kind>::extend(S& successor)
{
    const auto& repository = successor.repository();
    detail::for_each_state<Kind>(successor,
                                 [&](urd::builder<State<Kind>, StateRepository<Kind>>& state)
                                 {
                                     // A state that has its index is registered: the lookup gave it its derived atoms.
                                     if (state.index.is_none())
                                         extend(state, repository);
                                 });
    // An outcome's metric reads its state closed under the axioms.
    if constexpr (!std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>>)
        detail::for_each_outcome<typename detail::environment_of<S>::type, Kind>(
            successor.builder,
            [&](auto& outcome)
            {
                auto& node = urd::built(outcome.node);
                node.metric = evaluate_successor_metric(repository, urd::built(node.state), Accumulators { node.total_cost, node.total_time });
            });
    successor.closed = true;
}

namespace detail
{
namespace
{
/// Whether the transition that gave `successor` can happen (SuccessorGenerator::applicable, alike in both kinds).
template<TaskKind Kind, GeneratedSuccessor<Kind> S>
bool successor_applicable(SuccessorGenerator<Kind>& generator, S& successor)
{
    require_closed(successor, "SuccessorGenerator::applicable");
    const auto& repository = successor.repository();
    if constexpr (std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>>)
    {
        return generator.applicable(StateBuilderView<Kind>(successor.state.get(), &repository));
    }
    else
    {
        auto any_valid = false;
        detail::for_each_outcome<typename detail::environment_of<S>::type, Kind>(successor.builder,
                                                                                 [&](auto& outcome)
                                                                                 {
                                                                                     if (detail::check_over_all(generator, repository, outcome))
                                                                                         any_valid = true;
                                                                                 });
        if (!any_valid)
            clear_outcomes(successor.builder);
        return any_valid;
    }
}
}
}

template<TaskKind Kind>
template<GeneratedSuccessor<Kind> S>
bool SuccessorGenerator<Kind>::applicable(S& successor)
{ return detail::successor_applicable<Kind>(*this, successor); }

template<TaskKind Kind>
template<GeneratedSuccessor<Kind> S>
void StateRepository<Kind>::find(S& successor)
{
    if constexpr (std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>>)
    {
        if (successor.state == nullptr)
            throw std::invalid_argument("StateRepository::find: the successor was consumed: insert or node made its node.");
        if (!successor.parent.has_value())
            throw std::logic_error("StateRepository::find: the successor has no parent: the environment writes it (for_each_successor, successor).");
        // Looked up as its changes to its parent where the parent's storage is this one.
        const auto hint = SuccessorHint<Kind>::of(*successor.parent, successor.delta, *this);
        if (hint.has_value())
        {
            if (this->find(*successor.state, builders(), *hint).has_value())
                successor.closed = true;
        }
        else if (this->find(*successor.state, builders()).has_value())
            successor.closed = true;
    }
    else
    {
        detail::for_each_state<Kind>(successor, [&](urd::builder<State<Kind>, StateRepository<Kind>>& state) { this->find(state, builders()); });
    }
}

template<TaskKind Kind>
template<NatureEnvironment E>
SuccessorBuilder<E, Kind> StateRepository<Kind>::insert(SuccessorBuilder<E, Kind>& successor)
{
    detail::require_closed(successor, "StateRepository::insert");
    auto& kept = successor.builder;
    detail::for_each_outcome<E, Kind>(kept,
                                      [&](auto& outcome)
                                      {
                                          auto& state = urd::built(urd::built(outcome.node).state);
                                          if (state.index.is_none())
                                              this->insert(state, builders());
                                      });
    // Its label stored where it is built: its records (an action's binding, a row of its own, into the task's repository,
    // which this one nests) first.
    if (std::holds_alternative<urd::built_child<TransitionVariant, StateRepository<Kind>>>(kept.label))
        kept.label = this->insert(urd::built(kept.label), builders()).first.index();
    return SuccessorBuilder<E, Kind> { urd::take(kept), this, true };
}

template<TaskKind Kind>
Environment<DeterministicTag, Kind>::Environment(SuccessorGeneratorPtr<Kind> successor_generator,
                                                 StateRepositoryPtr<Kind> state_repository,
                                                 AxiomEvaluatorPtr<Kind> axiom_evaluator) :
    m_successor_generator(std::move(successor_generator)),
    m_state_repository(std::move(state_repository)),
    m_axiom_evaluator(std::move(axiom_evaluator))
{ detail::require<DeterministicTag>(m_successor_generator, m_state_repository, m_axiom_evaluator); }

template<TaskKind Kind>
bool Environment<DeterministicTag, Kind>::enumerate(const NodeBuilderView<Kind>& node,
                                                    const std::function<bool(SuccessorBuilder<DeterministicTag, Kind>&)>& visit,
                                                    const SuccessorOptions<Kind>& options)
{
    check_repository(*m_state_repository, node);
    return detail::for_each_successor<DeterministicTag>(*m_successor_generator, node, visit, options);
}

template<TaskKind Kind>
template<typename Transition>
SuccessorBuilder<DeterministicTag, Kind> Environment<DeterministicTag, Kind>::successor(const NodeBuilderView<Kind>& node, const Transition& transition)
{ return detail::successor<DeterministicTag>(*m_successor_generator, node, transition, *m_state_repository); }

template<TaskKind Kind>
template<typename Transition>
SuccessorBuilder<DeterministicTag, Kind>
Environment<DeterministicTag, Kind>::successor(const NodeBuilderView<Kind>& node, const Transition& transition, ScheduleRecorder& recorder)
{ return detail::successor<DeterministicTag>(*m_successor_generator, node, transition, *m_state_repository, recorder); }

template<NatureEnvironment E, TaskKind Kind>
Environment<E, Kind>::Environment(SuccessorGeneratorPtr<Kind> successor_generator,
                                  StateRepositoryPtr<Kind> state_repository,
                                  AxiomEvaluatorPtr<Kind> axiom_evaluator) :
    m_successor_generator(std::move(successor_generator)),
    m_state_repository(std::move(state_repository)),
    m_axiom_evaluator(std::move(axiom_evaluator))
{ detail::require<E>(m_successor_generator, m_state_repository, m_axiom_evaluator); }

template<NatureEnvironment E, TaskKind Kind>
SuccessorBuilder<E, Kind> Environment<E, Kind>::initial_successor()
{
    auto& repository = *m_state_repository;
    const auto& task = *repository.task();
    auto& fdr = *task.fdr_context();
    auto initial_node = repository.initial_node(*m_axiom_evaluator).release();
    const auto initial = NodeBuilderView<Kind>(&initial_node, &repository);
    const auto initial_state = initial.state().unpack();
    const auto accumulators = initial_accumulators(task);

    // The outcomes of each probabilistic initial effect, by effect.
    auto choices = std::vector<std::vector<formalism::InitialOutcomeView>>();
    for (const auto outcome : task.task().initial_outcomes())
    {
        if (choices.size() <= outcome.choice())
            choices.resize(outcome.choice() + 1);
        choices[outcome.choice()].push_back(outcome);
    }

    auto out = SuccessorBuilder<E, Kind> {};
    out.state_repository = &repository;
    start_successor(out.builder, repository, [&](auto& label) { build_initial_transition(label, repository.builders()); });
    auto picks = std::vector<std::size_t>(choices.size(), 0);
    // ponytail: the joint outcomes listed one by one (their number is the product of the effects' outcomes), as a
    // transition's are.
    const auto make = [&](std::span<const std::size_t> picked, auto& outcome)
    {
        return build_outcome(
            initial,
            outcome,
            [&](urd::builder<State<Kind>, StateRepository<Kind>>& state)
            {
                state.assign_unextended_part(initial_state);
                // Each effect's deletes, then its adds (an add wins, as in PDDL), then its values.
                for (const auto polarity : { false, true })
                    for (std::size_t choice = 0; choice < choices.size(); ++choice)
                        for (const auto literal : choices[choice][picked[choice]].literals())
                        {
                            if (literal.polarity() != polarity)
                                continue;
                            const auto fact = fdr.fact(literal.atom());
                            if (polarity)
                                state.set(fact);
                            else if (initial_state.fact_storage().get(fact.variable().index()) == fact.value())
                                state.set(urd::data<formalism::FDRFact<formalism::FluentTag>> { fact.variable().index(), formalism::FDRValue::none() });
                        }
                for (std::size_t choice = 0; choice < choices.size(); ++choice)
                    for (const auto value : choices[choice][picked[choice]].fterm_values())
                        state.set(value.fterm().index(), value.value());
                return Applied { accumulators, true };
            });
    };
    auto& outcomes = [&]() -> auto&
    {
        if constexpr (std::same_as<E, GeneralTag>)
            return urd::builder_of(out.builder.distributions.emplace_back(), repository.builders()).outcomes;
        else
            return out.builder.outcomes;
    }();
    while (true)
    {
        auto probability = ygg::float_t { 1 };
        for (std::size_t choice = 0; choice < choices.size(); ++choice)
            probability *= choices[choice][picks[choice]].probability();
        add_outcome<E>(repository, outcomes, probability, std::span<const std::size_t>(picks), make);
        auto position = std::size_t { 0 };
        while (position < picks.size() && ++picks[position] == choices[position].size())
            picks[position++] = 0;
        if (position == picks.size())
            break;
    }
    return out;
}

template<NatureEnvironment E, TaskKind Kind>
std::vector<OwnedSuccessorBuilderView<E, Kind>> Environment<E, Kind>::successors(const NodeBuilderView<Kind>& node, bool insert)
{ return detail::successors<E>(*m_successor_generator, node, *m_state_repository, *m_axiom_evaluator, insert); }

template<NatureEnvironment E, TaskKind Kind>
bool Environment<E, Kind>::enumerate(const NodeBuilderView<Kind>& node,
                                     const std::function<bool(SuccessorBuilder<E, Kind>&)>& visit,
                                     const SuccessorOptions<Kind>& options)
{
    check_repository(*m_state_repository, node);
    return detail::for_each_successor<E>(*m_successor_generator, node, visit, options);
}

template<NatureEnvironment E, TaskKind Kind>
template<typename Transition>
SuccessorBuilder<E, Kind> Environment<E, Kind>::successor(const NodeBuilderView<Kind>& node, const Transition& transition)
{ return detail::successor<E>(*m_successor_generator, node, transition, *m_state_repository); }

template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<DeterministicTag, GroundTag>>(SuccessorBuilder<DeterministicTag, GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<DeterministicTag, GroundTag>>(SuccessorBuilder<DeterministicTag, GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<DeterministicTag, GroundTag>>(SuccessorBuilder<DeterministicTag, GroundTag>&);
template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<NondeterministicTag, GroundTag>>(SuccessorBuilder<NondeterministicTag, GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<NondeterministicTag, GroundTag>>(SuccessorBuilder<NondeterministicTag, GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<NondeterministicTag, GroundTag>>(SuccessorBuilder<NondeterministicTag, GroundTag>&);
template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<ProbabilisticTag, GroundTag>>(SuccessorBuilder<ProbabilisticTag, GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<ProbabilisticTag, GroundTag>>(SuccessorBuilder<ProbabilisticTag, GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<ProbabilisticTag, GroundTag>>(SuccessorBuilder<ProbabilisticTag, GroundTag>&);
template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<GeneralTag, GroundTag>>(SuccessorBuilder<GeneralTag, GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<GeneralTag, GroundTag>>(SuccessorBuilder<GeneralTag, GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<GeneralTag, GroundTag>>(SuccessorBuilder<GeneralTag, GroundTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<DeterministicTag, LiftedTag>>(SuccessorBuilder<DeterministicTag, LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<DeterministicTag, LiftedTag>>(SuccessorBuilder<DeterministicTag, LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<DeterministicTag, LiftedTag>>(SuccessorBuilder<DeterministicTag, LiftedTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<NondeterministicTag, LiftedTag>>(SuccessorBuilder<NondeterministicTag, LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<NondeterministicTag, LiftedTag>>(SuccessorBuilder<NondeterministicTag, LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<NondeterministicTag, LiftedTag>>(SuccessorBuilder<NondeterministicTag, LiftedTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<ProbabilisticTag, LiftedTag>>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<ProbabilisticTag, LiftedTag>>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<ProbabilisticTag, LiftedTag>>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<GeneralTag, LiftedTag>>(SuccessorBuilder<GeneralTag, LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<GeneralTag, LiftedTag>>(SuccessorBuilder<GeneralTag, LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<GeneralTag, LiftedTag>>(SuccessorBuilder<GeneralTag, LiftedTag>&);

template SuccessorBuilder<NondeterministicTag, GroundTag>
StateRepository<GroundTag>::insert<NondeterministicTag>(SuccessorBuilder<NondeterministicTag, GroundTag>&);
template class Environment<NondeterministicTag, GroundTag>;
template SuccessorBuilder<NondeterministicTag, GroundTag>
Environment<NondeterministicTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template SuccessorBuilder<NondeterministicTag, GroundTag>
Environment<NondeterministicTag, GroundTag>::successor<TransitionVariantView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionVariantView<GroundTag>&);
template SuccessorBuilder<NondeterministicTag, GroundTag>
Environment<NondeterministicTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                       const TransitionVariantChildView<GroundTag>&);
template SuccessorBuilder<ProbabilisticTag, GroundTag> StateRepository<GroundTag>::insert<ProbabilisticTag>(SuccessorBuilder<ProbabilisticTag, GroundTag>&);
template class Environment<ProbabilisticTag, GroundTag>;
template SuccessorBuilder<ProbabilisticTag, GroundTag>
Environment<ProbabilisticTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template SuccessorBuilder<ProbabilisticTag, GroundTag>
Environment<ProbabilisticTag, GroundTag>::successor<TransitionVariantView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionVariantView<GroundTag>&);
template SuccessorBuilder<ProbabilisticTag, GroundTag>
Environment<ProbabilisticTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionVariantChildView<GroundTag>&);
template SuccessorBuilder<GeneralTag, GroundTag> StateRepository<GroundTag>::insert<GeneralTag>(SuccessorBuilder<GeneralTag, GroundTag>&);
template class Environment<GeneralTag, GroundTag>;
template SuccessorBuilder<GeneralTag, GroundTag> Environment<GeneralTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                                                           const TransitionLabel<GroundTag>&);
template SuccessorBuilder<GeneralTag, GroundTag> Environment<GeneralTag, GroundTag>::successor<TransitionVariantView<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                                                          const TransitionVariantView<GroundTag>&);
template SuccessorBuilder<GeneralTag, GroundTag>
Environment<GeneralTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionVariantChildView<GroundTag>&);
template SuccessorBuilder<NondeterministicTag, LiftedTag>
StateRepository<LiftedTag>::insert<NondeterministicTag>(SuccessorBuilder<NondeterministicTag, LiftedTag>&);
template class Environment<NondeterministicTag, LiftedTag>;
template SuccessorBuilder<NondeterministicTag, LiftedTag>
Environment<NondeterministicTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<NondeterministicTag, LiftedTag>
Environment<NondeterministicTag, LiftedTag>::successor<TransitionVariantView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionVariantView<LiftedTag>&);
template SuccessorBuilder<NondeterministicTag, LiftedTag>
Environment<NondeterministicTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                       const TransitionVariantChildView<LiftedTag>&);
template SuccessorBuilder<ProbabilisticTag, LiftedTag> StateRepository<LiftedTag>::insert<ProbabilisticTag>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&);
template class Environment<ProbabilisticTag, LiftedTag>;
template SuccessorBuilder<ProbabilisticTag, LiftedTag>
Environment<ProbabilisticTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<ProbabilisticTag, LiftedTag>
Environment<ProbabilisticTag, LiftedTag>::successor<TransitionVariantView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionVariantView<LiftedTag>&);
template SuccessorBuilder<ProbabilisticTag, LiftedTag>
Environment<ProbabilisticTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionVariantChildView<LiftedTag>&);
template SuccessorBuilder<GeneralTag, LiftedTag> StateRepository<LiftedTag>::insert<GeneralTag>(SuccessorBuilder<GeneralTag, LiftedTag>&);
template class Environment<GeneralTag, LiftedTag>;
template SuccessorBuilder<GeneralTag, LiftedTag> Environment<GeneralTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                                                           const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<GeneralTag, LiftedTag> Environment<GeneralTag, LiftedTag>::successor<TransitionVariantView<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                                                          const TransitionVariantView<LiftedTag>&);
template SuccessorBuilder<GeneralTag, LiftedTag>
Environment<GeneralTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionVariantChildView<LiftedTag>&);

template class Environment<DeterministicTag, GroundTag>;
template SuccessorBuilder<DeterministicTag, GroundTag>
Environment<DeterministicTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template SuccessorBuilder<DeterministicTag, GroundTag>
Environment<DeterministicTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&, ScheduleRecorder&);
template SuccessorBuilder<DeterministicTag, GroundTag>
Environment<DeterministicTag, GroundTag>::successor<TransitionVariantView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionVariantView<GroundTag>&);
template SuccessorBuilder<DeterministicTag, GroundTag>
Environment<DeterministicTag, GroundTag>::successor<TransitionVariantView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionVariantView<GroundTag>&, ScheduleRecorder&);
template SuccessorBuilder<DeterministicTag, GroundTag>
Environment<DeterministicTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionVariantChildView<GroundTag>&);
template SuccessorBuilder<DeterministicTag, GroundTag>
Environment<DeterministicTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionVariantChildView<GroundTag>&, ScheduleRecorder&);
template class Environment<DeterministicTag, LiftedTag>;
template SuccessorBuilder<DeterministicTag, LiftedTag>
Environment<DeterministicTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<DeterministicTag, LiftedTag>
Environment<DeterministicTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&, ScheduleRecorder&);
template SuccessorBuilder<DeterministicTag, LiftedTag>
Environment<DeterministicTag, LiftedTag>::successor<TransitionVariantView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionVariantView<LiftedTag>&);
template SuccessorBuilder<DeterministicTag, LiftedTag>
Environment<DeterministicTag, LiftedTag>::successor<TransitionVariantView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionVariantView<LiftedTag>&, ScheduleRecorder&);
template SuccessorBuilder<DeterministicTag, LiftedTag>
Environment<DeterministicTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionVariantChildView<LiftedTag>&);
template SuccessorBuilder<DeterministicTag, LiftedTag>
Environment<DeterministicTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionVariantChildView<LiftedTag>&, ScheduleRecorder&);

}
