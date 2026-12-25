// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/successors/successors.hpp"

#include "check_repository.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/general/environment.hpp"
#include "tyr/planning/environments/successors/environment.hpp"
#include "tyr/planning/nodes/metric.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/require_same_task.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_builder.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/task.hpp"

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
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>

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
    require_same_task<Kind>(
        fmt::format("Environment: the {} environment's successor generator, state repository and axiom evaluator are not of one task.", environment_name<E>()),
        *generator,
        *repository,
        *axiom_evaluator);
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
    const auto open_actions = state.timeline().open();
    for (std::uint32_t open = 0; open < open_actions.size(); ++open)
    {
        build_end_transition(*built, repository.builders(), urd::resolve(urd::held_key(open_actions[open].action()), *generator.task()->repository()), open);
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
    const auto actions = generator.applicable_actions(node, static_cast<const ActionBindingFilter<Kind>&>(options));
    if (!options.arrange)
        return for_each_label(generator, actions, [&](const TransitionLabel<Kind>& label) { return expand(actions, label); });

    // The labels kept (copies of the transitions offered), their views, and their order, drawn from the node's
    // repository's buffers.
    const auto& repository = node.context();
    auto& buffers = repository.buffers();
    auto kept = buffers.template draw<urd::Store<urd::sequence<TransitionVariantBuilder<Kind>>>>();
    const auto keep = [&](const TransitionLabel<Kind>& label)
    {
        kept->push_back(urd::record(label));
        return true;
    };
    if (!for_each_label(generator, actions, keep))
        return false;

    auto labels = buffers.template draw<urd::Store<urd::sequence<TransitionLabel<Kind>>>>();
    for (const auto& transition : *kept)
        labels->push_back(TransitionLabel<Kind>(&transition, &repository));
    auto order = buffers.template draw<urd::Store<urd::sequence<std::size_t>>>();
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

/// Calls `visit` with each outcome of `successor` (a general successor's are its distributions') that did not fail: the
/// builders generating it made (built).
template<NatureEnvironment E, TaskKind Kind, typename Visit>
void for_each_outcome(SuccessorBuilder<E, Kind>& successor, Visit visit)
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
bool write_action(const ApplicableActions<Kind>& actions,
                  Binding binding,
                  SuccessorGenerator<Kind>& generator,
                  const StateRepository<Kind>& repository,
                  SuccessorBuilder<E, Kind>& out,
                  Recorder&... recorder)
{
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        return generator.generate_successor(actions, binding, repository, out, recorder...);
    }
    else
    {
        static_assert(sizeof...(Recorder) == 0, "successor: only a deterministic successor is recorded.");
        generator.template generate_successor<E>(actions, binding, repository, out);
        return has_outcomes(out);
    }
}

/// Writes into `out` the successor of `node` by ending the open action at position `open` in environment E; whether it can
/// happen.
template<EnvironmentTag E, TaskKind Kind, typename... Recorder>
bool write_end(const NodeBuilderView<Kind>& node,
               std::uint32_t open,
               SuccessorGenerator<Kind>& generator,
               const StateRepository<Kind>& repository,
               SuccessorBuilder<E, Kind>& out,
               Recorder&... recorder)
{
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        return generator.generate_end_successor(node, open, repository, out, recorder...);
    }
    else
    {
        static_assert(sizeof...(Recorder) == 0, "successor: only a deterministic successor is recorded.");
        generator.template generate_end_successor<E>(node, open, repository, out);
        return has_outcomes(out);
    }
}

/// Writes into `out` the successor of `node` by the next timed initial literals in environment E; whether it can happen.
template<EnvironmentTag E, TaskKind Kind, typename... Recorder>
bool write_timed_literals(const NodeBuilderView<Kind>& node,
                          SuccessorGenerator<Kind>& generator,
                          const StateRepository<Kind>& repository,
                          SuccessorBuilder<E, Kind>& out,
                          Recorder&... recorder)
{
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        return generator.generate_timed_literal_successor(node, repository, out, recorder...);
    }
    else
    {
        static_assert(sizeof...(Recorder) == 0, "successor: only a deterministic successor is recorded.");
        generator.template generate_timed_literal_successor<E>(node, repository, out);
        return has_outcomes(out);
    }
}

/// Writes into `out` the successor of `node`, the initial node, by the task's initial outcomes in environment E; whether
/// it can happen. It is no happening: nothing to record.
template<EnvironmentTag E, TaskKind Kind, typename... Recorder>
bool write_initial(const NodeBuilderView<Kind>& node,
                   SuccessorGenerator<Kind>& generator,
                   const StateRepository<Kind>& repository,
                   SuccessorBuilder<E, Kind>& out,
                   Recorder&... /*recorder*/)
{
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        return generator.generate_initial_successor(node, repository, out);
    }
    else
    {
        generator.template generate_initial_successor<E>(node, repository, out);
        return has_outcomes(out);
    }
}

/// Writes into `out` the successor of `node` by `binding` alone: the other applicable bindings are not computed.
template<EnvironmentTag E, TaskKind Kind, formalism::ActionRowViewConcept Binding, typename... Recorder>
bool write_action(const NodeBuilderView<Kind>& node,
                  Binding binding,
                  SuccessorGenerator<Kind>& generator,
                  const StateRepository<Kind>& repository,
                  SuccessorBuilder<E, Kind>& out,
                  Recorder&... recorder)
{
    const auto actions = generator.applicable_actions(node, ActionBindingFilter<Kind> { .action = formalism::action_of(binding), .accept = {}, .stop = {} });
    return write_action<E>(actions, binding, generator, repository, out, recorder...);
}

/// The node a transition is written from: that of the applicable actions it was offered with, or the node itself.
template<TaskKind Kind>
NodeBuilderView<Kind> node_of(const ApplicableActions<Kind>& actions)
{ return actions.node(); }

template<TaskKind Kind>
NodeBuilderView<Kind> node_of(const NodeBuilderView<Kind>& node)
{ return node; }

/// Writes into `out` the successor by `transition` (a label, or a successor's label as its view reads it) from `where`
/// (the applicable actions it was offered with, or a node) in environment E; whether it can happen. An action's binding
/// is read as the label holds it: an interned row (through the task's repository, which the state repository nests), or
/// a row of its own.
template<EnvironmentTag E, TaskKind Kind, typename Where, typename Reading, typename... Recorder>
bool write(const Where& where,
           const Reading& transition,
           SuccessorGenerator<Kind>& generator,
           const StateRepository<Kind>& repository,
           SuccessorBuilder<E, Kind>& out,
           Recorder&... recorder)
{
    return visit_transition(transition,
                            [&]<typename V>(const V& view) -> bool
                            {
                                using T = urd::view_kind_t<V>;
                                if constexpr (std::same_as<T, ActionTransition>)
                                {
                                    // Its binding in the form the label holds it: an interned row, or one built of its own.
                                    return urd::visit_view(view.binding(),
                                                           [&]<typename R>(const R& row) -> bool
                                                           { return write_action<E>(where, row, generator, repository, out, recorder...); });
                                }
                                else if constexpr (std::same_as<T, EndTransition>)
                                    return write_end<E>(node_of<Kind>(where), view.open(), generator, repository, out, recorder...);
                                else if constexpr (std::same_as<T, TimedLiteralTransition>)
                                    return write_timed_literals<E>(node_of<Kind>(where), generator, repository, out, recorder...);
                                else
                                    return write_initial<E>(node_of<Kind>(where), generator, repository, out, recorder...);
                            });
}

/// std::invalid_argument where `transition` is the initial transition and `node` is not the initial node (its state not the
/// task's initial state, as `repository` registers it closed under `axiom_evaluator`'s axioms): the initial transition
/// draws the task's initial outcomes, which follow the initial node only.
template<TaskKind Kind, typename Transition>
void require_initial_node(const NodeBuilderView<Kind>& node,
                          const Transition& transition,
                          StateRepository<Kind>& repository,
                          AxiomEvaluator<Kind>& axiom_evaluator)
{
    const auto initial = visit_transition(transition, []<typename V>(const V&) { return std::same_as<urd::view_kind_t<V>, InitialTransition>; });
    if (!initial)
        return;
    const auto initial_state = repository.initial_state(axiom_evaluator);
    if (node.state().unpack().pack().index() != initial_state->index)
        throw std::invalid_argument("successor: the initial transition follows the initial node only.");
}

/// The successor of `node` by `transition` in environment E, written into a new successor (a deterministic one's state a
/// builder of `repository`'s pool, its parent the node's state, its label `transition`); `recorder` (none, or one
/// ScheduleRecorder) records its happening. The initial transition follows the initial node only (require_initial_node).
template<EnvironmentTag E, TaskKind Kind, typename Transition, typename... Recorder>
auto successor(SuccessorGenerator<Kind>& generator,
               const NodeBuilderView<Kind>& node,
               const Transition& transition,
               StateRepository<Kind>& repository,
               AxiomEvaluator<Kind>& axiom_evaluator,
               Recorder&... recorder);

/// A successor's label as its view reads it: the successor's own transition, its builder's view.
template<EnvironmentTag E, TaskKind Kind, typename... Recorder>
auto successor(SuccessorGenerator<Kind>& generator,
               const NodeBuilderView<Kind>& node,
               const TransitionVariantChildView<Kind>& transition,
               StateRepository<Kind>& repository,
               AxiomEvaluator<Kind>& axiom_evaluator,
               Recorder&... recorder)
{
    return successor<E, Kind, TransitionLabel<Kind>>(generator,
                                                     node,
                                                     std::get<TransitionLabel<Kind>>(transition.form()),
                                                     repository,
                                                     axiom_evaluator,
                                                     recorder...);
}

template<EnvironmentTag E, TaskKind Kind, typename Transition, typename... Recorder>
auto successor(SuccessorGenerator<Kind>& generator,
               const NodeBuilderView<Kind>& node,
               const Transition& transition,
               StateRepository<Kind>& repository,
               AxiomEvaluator<Kind>& axiom_evaluator,
               Recorder&... recorder)
{
    check_repository(repository, node);
    require_initial_node(node, transition, repository, axiom_evaluator);
    auto out = SuccessorBuilder<E, Kind> {};
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        // Its node's state a builder of the repository's pool, its parent the node's state; none where it cannot happen.
        auto state = repository.state_builder();
        state->parent = node.state().unpack();
        urd::builder_of(out.node, repository.builders()).state = std::move(state);
        if (!write<E>(node, transition, generator, repository, out, recorder...))
            return std::optional<SuccessorBuilder<E, Kind>>();
        return std::optional<SuccessorBuilder<E, Kind>>(std::move(out));
    }
    else
    {
        static_cast<void>(write<E>(node, transition, generator, repository, out, recorder...));
        return out;
    }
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
        // One successor of the repository's pool reused across the transitions (a callback that took its node or state gets
        // a fresh one next); its state's parent the node's state, unpacked once.
        auto written = ygg::formalism::checkout<Successor<DeterministicTag, Kind>>(repository.builders());
        const auto parent = node.state().unpack();
        const auto expand = [&](const ApplicableActions<Kind>& actions, const TransitionLabel<Kind>& transition)
        {
            auto& state = urd::builder_of(written->node, repository.builders()).state;
            if (const auto* built = std::get_if<urd::built_child<State<Kind>, StateRepository<Kind>>>(&state); built == nullptr || !*built)
                state = repository.state_builder();
            urd::built(state).parent = parent;
            return !write<E>(actions, transition, generator, repository, *written) || callback(*written);
        };
        return enumerate(generator, node, options, expand);
    }
    else
    {
        // One of the node's repository's builders, reused across its successors (back to its pool when this returns).
        auto written = ygg::formalism::checkout<Successor<E, Kind>>(repository.builders());
        const auto expand = [&](const ApplicableActions<Kind>& actions, const TransitionLabel<Kind>& transition)
        { return !write<E>(actions, transition, generator, repository, *written) || callback(*written); };
        return enumerate(generator, node, options, expand);
    }
}

/// Appends `successor` to `out` where it can happen, its states closed under the axioms: registered with `insert`, taken
/// as builders without.
template<EnvironmentTag E, TaskKind Kind>
void keep(SuccessorBuilder<E, Kind>& successor,
          SuccessorGenerator<Kind>& generator,
          StateRepository<Kind>& repository,
          AxiomEvaluator<Kind>& axiom_evaluator,
          bool insert,
          urd::Store<urd::sequence<OwnedSuccessorBuilderView<E, Kind>>>& out)
{
    if (insert)
        repository.find(successor);
    axiom_evaluator.extend(successor, repository);
    if (!generator.applicable(successor, repository))
        return;
    if (insert)
        out.emplace_back(repository.insert(successor), &repository);
    else
        out.emplace_back(std::exchange(successor, {}), &repository);
}

/// The successors of `node` in environment E, every step at once.
template<EnvironmentTag E, TaskKind Kind>
urd::Store<urd::sequence<OwnedSuccessorBuilderView<E, Kind>>> successors(SuccessorGenerator<Kind>& generator,
                                                                         const NodeBuilderView<Kind>& node,
                                                                         StateRepository<Kind>& repository,
                                                                         AxiomEvaluator<Kind>& axiom_evaluator,
                                                                         bool insert)
{
    check_repository(repository, node);
    auto result = urd::Store<urd::sequence<OwnedSuccessorBuilderView<E, Kind>>> {};
    const auto expand = [&](SuccessorBuilder<E, Kind>& successor)
    {
        keep(successor, generator, repository, axiom_evaluator, insert, result);
        return true;
    };
    for_each_successor<E>(generator, node, std::function<bool(SuccessorBuilder<E, Kind>&)>(std::cref(expand)), SuccessorOptions<Kind> {});
    return result;
}

/// The builders of each kind a general successor is moved into (TypedSuccessors::of), reused across a node's successors.
template<TaskKind Kind>
struct TypedSuccessors
{
    SuccessorBuilder<DeterministicTag, Kind>* deterministic;
    SuccessorBuilder<NondeterministicTag, Kind>* nondeterministic;
    SuccessorBuilder<ProbabilisticTag, Kind>* probabilistic;
};

/// Makes `out` hold `count` outcome children, each built (of the repository's pools), reusing those it holds.
template<typename Outcomes, TaskKind Kind>
void resize_outcomes(Outcomes& out, std::size_t count, const StateRepository<Kind>& repository)
{
    out.resize(std::min(out.size(), count));
    while (out.size() < count)
        urd::builder_of(out.emplace_back(), repository.builders());
}

/// The successor `written` (written in the general environment, with distributions) as the kind its shape is: one
/// distribution of one outcome deterministic, several of one outcome each nondeterministic, one of several outcomes
/// probabilistic, swapped into that kind's builder of `typed` (its label and its outcomes' nodes: their handles, nothing
/// copied; swap_back returns them); otherwise `written` itself.
template<TaskKind Kind>
GeneralSuccessorRef<Kind> typed_successor(SuccessorBuilder<GeneralTag, Kind>& written, TypedSuccessors<Kind> typed, const StateRepository<Kind>& repository)
{
    const auto num_outcomes = [](const auto& distribution) { return urd::built(distribution).outcomes.size(); };
    const auto single = std::ranges::all_of(written.distributions, [&](const auto& distribution) { return num_outcomes(distribution) == 1; });
    if (written.distributions.size() == 1 && single)
    {
        auto& outcome = urd::built(urd::built(written.distributions.front()).outcomes.front());
        std::swap(typed.deterministic->label, written.label);
        std::swap(typed.deterministic->node, outcome.node);
        return typed.deterministic;
    }
    else if (single)
    {
        auto& out = *typed.nondeterministic;
        std::swap(out.label, written.label);
        resize_outcomes(out.outcomes, written.distributions.size(), repository);
        for (std::size_t i = 0; i < out.outcomes.size(); ++i)
        {
            auto& outcome = urd::built(urd::built(written.distributions[i]).outcomes.front());
            auto& swapped = urd::built(out.outcomes[i]);
            std::swap(swapped.node, outcome.node);
            swapped.failed = outcome.failed;
        }
        return &out;
    }
    else if (written.distributions.size() == 1)
    {
        auto& out = *typed.probabilistic;
        auto& outcomes = urd::built(written.distributions.front()).outcomes;
        std::swap(out.label, written.label);
        resize_outcomes(out.outcomes, outcomes.size(), repository);
        for (std::size_t i = 0; i < out.outcomes.size(); ++i)
        {
            auto& outcome = urd::built(outcomes[i]);
            auto& swapped = urd::built(out.outcomes[i]);
            std::swap(swapped.node, outcome.node);
            swapped.probability = outcome.probability;
            swapped.failed = outcome.failed;
        }
        return &out;
    }
    else
    {
        return &written;
    }
}

/// Gives `written` back the handles typed_successor swapped into `typed`, those the visitor left there: the general
/// successor keeps its own builders, which the next write reuses (a builder of the pools never written would grow on its
/// first write).
template<TaskKind Kind>
void swap_back(SuccessorBuilder<GeneralTag, Kind>& written, GeneralSuccessorRef<Kind> typed)
{
    std::visit(
        [&written]<typename S>(S* successor)
        {
            if constexpr (std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>>)
            {
                std::swap(successor->label, written.label);
                std::swap(successor->node, urd::built(urd::built(written.distributions.front()).outcomes.front()).node);
            }
            else if constexpr (std::same_as<S, SuccessorBuilder<NondeterministicTag, Kind>>)
            {
                std::swap(successor->label, written.label);
                for (std::size_t i = 0; i < successor->outcomes.size(); ++i)
                    std::swap(urd::built(successor->outcomes[i]).node, urd::built(urd::built(written.distributions[i]).outcomes.front()).node);
            }
            else if constexpr (std::same_as<S, SuccessorBuilder<ProbabilisticTag, Kind>>)
            {
                std::swap(successor->label, written.label);
                auto& outcomes = urd::built(written.distributions.front()).outcomes;
                for (std::size_t i = 0; i < successor->outcomes.size(); ++i)
                    std::swap(urd::built(successor->outcomes[i]).node, urd::built(outcomes[i]).node);
            }
        },
        typed);
}

/// Calls `callback` with the successor of each transition of `node` that `filter` lets through and that can happen, in the
/// general environment, as the kind its shape is (typed_successor). One successor of each kind, of the node's
/// repository's builders, is reused across the transitions.
template<TaskKind Kind>
bool for_each_general_successor(SuccessorGenerator<Kind>& generator,
                                const NodeBuilderView<Kind>& node,
                                const std::function<bool(GeneralSuccessorRef<Kind>)>& callback,
                                const ActionBindingFilter<Kind>& filter)
{
    const auto& repository = node.context();
    auto written = ygg::formalism::checkout<Successor<GeneralTag, Kind>>(repository.builders());
    auto deterministic = ygg::formalism::checkout<Successor<DeterministicTag, Kind>>(repository.builders());
    auto nondeterministic = ygg::formalism::checkout<Successor<NondeterministicTag, Kind>>(repository.builders());
    auto probabilistic = ygg::formalism::checkout<Successor<ProbabilisticTag, Kind>>(repository.builders());
    const auto typed = TypedSuccessors<Kind> { &*deterministic, &*nondeterministic, &*probabilistic };
    const auto expand = [&](const ApplicableActions<Kind>& actions, const TransitionLabel<Kind>& transition)
    {
        if (!write<GeneralTag>(actions, transition, generator, repository, *written))
            return true;
        const auto successor = typed_successor(*written, typed, repository);
        const auto result = callback(successor);
        swap_back(*written, successor);
        return result;
    };
    auto options = SuccessorOptions<Kind> {};
    static_cast<ActionBindingFilter<Kind>&>(options) = filter;
    return enumerate(generator, node, options, expand);
}

/// The successors of `node` in the general environment, every step at once, each in the list of its kind.
template<TaskKind Kind>
GeneralSuccessors<Kind> general_successors(SuccessorGenerator<Kind>& generator,
                                           const NodeBuilderView<Kind>& node,
                                           StateRepository<Kind>& repository,
                                           AxiomEvaluator<Kind>& axiom_evaluator,
                                           bool insert)
{
    check_repository(repository, node);
    auto result = GeneralSuccessors<Kind> {};
    const auto expand = [&](GeneralSuccessorRef<Kind> successor)
    {
        std::visit(
            [&]<typename S>(S* built)
            {
                if constexpr (std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>>)
                    keep(*built, generator, repository, axiom_evaluator, insert, result.deterministic);
                else if constexpr (std::same_as<S, SuccessorBuilder<NondeterministicTag, Kind>>)
                    keep(*built, generator, repository, axiom_evaluator, insert, result.nondeterministic);
                else if constexpr (std::same_as<S, SuccessorBuilder<ProbabilisticTag, Kind>>)
                    keep(*built, generator, repository, axiom_evaluator, insert, result.probabilistic);
                else
                    keep(*built, generator, repository, axiom_evaluator, insert, result.general);
            },
            successor);
        return true;
    };
    for_each_general_successor(generator, node, std::function<bool(GeneralSuccessorRef<Kind>)>(std::cref(expand)), ActionBindingFilter<Kind> {});
    return result;
}

/// The successor of `node` by `transition` in the general environment, as the kind its shape is; none where it cannot
/// happen.
template<TaskKind Kind, typename Transition>
std::optional<GeneralSuccessor<Kind>> general_successor(SuccessorGenerator<Kind>& generator,
                                                        const NodeBuilderView<Kind>& node,
                                                        const Transition& transition,
                                                        StateRepository<Kind>& repository,
                                                        AxiomEvaluator<Kind>& axiom_evaluator)
{
    auto written = successor<GeneralTag>(generator, node, transition, repository, axiom_evaluator);
    if (!has_outcomes(written))
        return std::nullopt;
    auto deterministic = SuccessorBuilder<DeterministicTag, Kind> {};
    auto nondeterministic = SuccessorBuilder<NondeterministicTag, Kind> {};
    auto probabilistic = SuccessorBuilder<ProbabilisticTag, Kind> {};
    const auto typed = TypedSuccessors<Kind> { &deterministic, &nondeterministic, &probabilistic };
    return std::visit([](auto* built) { return GeneralSuccessor<Kind>(std::move(*built)); }, typed_successor(written, typed, repository));
}
}

}

namespace detail
{
namespace
{
/// Calls `visit` with each state of `successor` (a builder of its repository): a deterministic one's state, or the states
/// of the outcomes that did not fail.
template<EnvironmentTag E, TaskKind Kind, typename Visit>
void for_each_state(SuccessorBuilder<E, Kind>& successor, Visit visit)
{
    if constexpr (std::same_as<E, DeterministicTag>)
        visit(state_of(successor));
    else
        detail::for_each_outcome(successor, [&](auto& outcome) { visit(urd::built(urd::built(outcome.node).state)); });
}

/// Calls `visit` with each node of `successor`: a deterministic one's, or those of its outcomes that did not fail.
template<EnvironmentTag E, TaskKind Kind, typename Visit>
void for_each_node(SuccessorBuilder<E, Kind>& successor, Visit visit)
{
    if constexpr (std::same_as<E, DeterministicTag>)
        visit(urd::built(successor.node));
    else
        detail::for_each_outcome(successor, [&](auto& outcome) { visit(urd::built(outcome.node)); });
}
}
}

template<TaskKind Kind>
template<GeneratedSuccessor<Kind> S>
void AxiomEvaluator<Kind>::extend(S& successor, const StateRepository<Kind>& repository)
{
    detail::for_each_state(successor,
                           [&](StateBuilder<Kind>& state)
                           {
                               // A state that has its index is registered: the lookup gave it its derived atoms.
                               if (state.index.is_none())
                                   extend(state, repository);
                           });
    // A node's metric reads its state closed under the axioms.
    detail::for_each_node(
        successor,
        [&](NodeBuilder<Kind>& node)
        { node.metric = evaluate_metric(StateContext<Kind> { repository, urd::built(node.state), Accumulators { node.total_cost, node.total_time } }); });
}

namespace detail
{
namespace
{
/// Whether the transition that gave `successor` can happen (SuccessorGenerator::applicable, alike in both kinds).
template<EnvironmentTag E, TaskKind Kind>
bool successor_applicable(SuccessorGenerator<Kind>& generator, SuccessorBuilder<E, Kind>& successor, const StateRepository<Kind>& repository)
{
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        return generator.applicable(StateBuilderView<Kind>(&state_of(successor), &repository));
    }
    else
    {
        auto any_valid = false;
        detail::for_each_outcome(successor,
                                 [&](auto& outcome)
                                 {
                                     if (detail::check_over_all(generator, repository, outcome))
                                         any_valid = true;
                                 });
        if (!any_valid)
            clear_outcomes(successor);
        return any_valid;
    }
}
}
}

template<TaskKind Kind>
template<GeneratedSuccessor<Kind> S>
bool SuccessorGenerator<Kind>::applicable(S& successor, const StateRepository<Kind>& repository)
{ return detail::successor_applicable(*this, successor, repository); }

template<TaskKind Kind>
template<GeneratedSuccessor<Kind> S>
void StateRepository<Kind>::find(S& successor)
{
    detail::for_each_state(successor, [&](StateBuilder<Kind>& state) { this->find(state); });
}

template<TaskKind Kind>
template<EnvironmentTag E>
SuccessorBuilder<E, Kind> StateRepository<Kind>::insert(SuccessorBuilder<E, Kind>& successor)
{
    detail::for_each_state(successor,
                           [&](StateBuilder<Kind>& state)
                           {
                               if (state.index.is_none())
                                   this->insert(state);
                           });
    return std::exchange(successor, {});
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
Environment<DeterministicTag, Kind>::Environment(const TaskPtr<Kind>& task) :
    Environment(SuccessorGenerator<Kind>::create(task), StateRepository<Kind>::create(task), AxiomEvaluator<Kind>::create(task))
{
}

template<TaskKind Kind>
bool Environment<DeterministicTag, Kind>::enumerate(const NodeBuilderView<Kind>& node,
                                                    const std::function<bool(SuccessorBuilder<DeterministicTag, Kind>&)>& visit,
                                                    const SuccessorOptions<Kind>& options)
{
    check_repository(*m_state_repository, node);
    return detail::for_each_successor<DeterministicTag>(*m_successor_generator, node, visit, options);
}

template<TaskKind Kind>
urd::Store<urd::sequence<OwnedSuccessorBuilderView<DeterministicTag, Kind>>> Environment<DeterministicTag, Kind>::successors(const NodeBuilderView<Kind>& node,
                                                                                                                             bool insert)
{ return detail::successors<DeterministicTag>(*m_successor_generator, node, *m_state_repository, *m_axiom_evaluator, insert); }

template<TaskKind Kind>
template<typename Transition>
std::optional<SuccessorBuilder<DeterministicTag, Kind>> Environment<DeterministicTag, Kind>::successor(const NodeBuilderView<Kind>& node,
                                                                                                       const Transition& transition)
{ return detail::successor<DeterministicTag>(*m_successor_generator, node, transition, *m_state_repository, *m_axiom_evaluator); }

template<TaskKind Kind>
template<typename Transition>
std::optional<SuccessorBuilder<DeterministicTag, Kind>>
Environment<DeterministicTag, Kind>::successor(const NodeBuilderView<Kind>& node, const Transition& transition, ScheduleRecorder& recorder)
{ return detail::successor<DeterministicTag>(*m_successor_generator, node, transition, *m_state_repository, *m_axiom_evaluator, recorder); }

template<OutcomeEnvironment E, TaskKind Kind>
Environment<E, Kind>::Environment(SuccessorGeneratorPtr<Kind> successor_generator,
                                  StateRepositoryPtr<Kind> state_repository,
                                  AxiomEvaluatorPtr<Kind> axiom_evaluator) :
    m_successor_generator(std::move(successor_generator)),
    m_state_repository(std::move(state_repository)),
    m_axiom_evaluator(std::move(axiom_evaluator))
{ detail::require<E>(m_successor_generator, m_state_repository, m_axiom_evaluator); }

template<OutcomeEnvironment E, TaskKind Kind>
Environment<E, Kind>::Environment(const TaskPtr<Kind>& task) :
    Environment(SuccessorGenerator<Kind>::create(task), StateRepository<Kind>::create(task), AxiomEvaluator<Kind>::create(task))
{
}

template<OutcomeEnvironment E, TaskKind Kind>
urd::Store<urd::sequence<OwnedSuccessorBuilderView<E, Kind>>> Environment<E, Kind>::successors(const NodeBuilderView<Kind>& node, bool insert)
{ return detail::successors<E>(*m_successor_generator, node, *m_state_repository, *m_axiom_evaluator, insert); }

template<OutcomeEnvironment E, TaskKind Kind>
bool Environment<E, Kind>::enumerate(const NodeBuilderView<Kind>& node,
                                     const std::function<bool(SuccessorBuilder<E, Kind>&)>& visit,
                                     const SuccessorOptions<Kind>& options)
{
    check_repository(*m_state_repository, node);
    return detail::for_each_successor<E>(*m_successor_generator, node, visit, options);
}

template<OutcomeEnvironment E, TaskKind Kind>
template<typename Transition>
SuccessorBuilder<E, Kind> Environment<E, Kind>::successor(const NodeBuilderView<Kind>& node, const Transition& transition)
{ return detail::successor<E>(*m_successor_generator, node, transition, *m_state_repository, *m_axiom_evaluator); }

template<TaskKind Kind>
Environment<GeneralTag, Kind>::Environment(SuccessorGeneratorPtr<Kind> successor_generator,
                                           StateRepositoryPtr<Kind> state_repository,
                                           AxiomEvaluatorPtr<Kind> axiom_evaluator) :
    m_successor_generator(std::move(successor_generator)),
    m_state_repository(std::move(state_repository)),
    m_axiom_evaluator(std::move(axiom_evaluator))
{ detail::require<GeneralTag>(m_successor_generator, m_state_repository, m_axiom_evaluator); }

template<TaskKind Kind>
Environment<GeneralTag, Kind>::Environment(const TaskPtr<Kind>& task) :
    Environment(SuccessorGenerator<Kind>::create(task), StateRepository<Kind>::create(task), AxiomEvaluator<Kind>::create(task))
{
}

template<TaskKind Kind>
GeneralSuccessors<Kind> Environment<GeneralTag, Kind>::successors(const NodeBuilderView<Kind>& node, bool insert)
{ return detail::general_successors(*m_successor_generator, node, *m_state_repository, *m_axiom_evaluator, insert); }

template<TaskKind Kind>
bool Environment<GeneralTag, Kind>::enumerate(const NodeBuilderView<Kind>& node,
                                              const std::function<bool(GeneralSuccessorRef<Kind>)>& visit,
                                              const ActionBindingFilter<Kind>& filter)
{
    check_repository(*m_state_repository, node);
    return detail::for_each_general_successor(*m_successor_generator, node, visit, filter);
}

template<TaskKind Kind>
template<typename Transition>
std::optional<GeneralSuccessor<Kind>> Environment<GeneralTag, Kind>::successor(const NodeBuilderView<Kind>& node, const Transition& transition)
{ return detail::general_successor(*m_successor_generator, node, transition, *m_state_repository, *m_axiom_evaluator); }

template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<DeterministicTag, GroundTag>>(SuccessorBuilder<DeterministicTag, GroundTag>&,
                                                                                               const StateRepository<GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<DeterministicTag, GroundTag>>(SuccessorBuilder<DeterministicTag, GroundTag>&,
                                                                                                       const StateRepository<GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<DeterministicTag, GroundTag>>(SuccessorBuilder<DeterministicTag, GroundTag>&);
template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<NondeterministicTag, GroundTag>>(SuccessorBuilder<NondeterministicTag, GroundTag>&,
                                                                                                  const StateRepository<GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<NondeterministicTag, GroundTag>>(SuccessorBuilder<NondeterministicTag, GroundTag>&,
                                                                                                          const StateRepository<GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<NondeterministicTag, GroundTag>>(SuccessorBuilder<NondeterministicTag, GroundTag>&);
template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<ProbabilisticTag, GroundTag>>(SuccessorBuilder<ProbabilisticTag, GroundTag>&,
                                                                                               const StateRepository<GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<ProbabilisticTag, GroundTag>>(SuccessorBuilder<ProbabilisticTag, GroundTag>&,
                                                                                                       const StateRepository<GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<ProbabilisticTag, GroundTag>>(SuccessorBuilder<ProbabilisticTag, GroundTag>&);
template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<GeneralTag, GroundTag>>(SuccessorBuilder<GeneralTag, GroundTag>&,
                                                                                         const StateRepository<GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<GeneralTag, GroundTag>>(SuccessorBuilder<GeneralTag, GroundTag>&,
                                                                                                 const StateRepository<GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<GeneralTag, GroundTag>>(SuccessorBuilder<GeneralTag, GroundTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<DeterministicTag, LiftedTag>>(SuccessorBuilder<DeterministicTag, LiftedTag>&,
                                                                                               const StateRepository<LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<DeterministicTag, LiftedTag>>(SuccessorBuilder<DeterministicTag, LiftedTag>&,
                                                                                                       const StateRepository<LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<DeterministicTag, LiftedTag>>(SuccessorBuilder<DeterministicTag, LiftedTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<NondeterministicTag, LiftedTag>>(SuccessorBuilder<NondeterministicTag, LiftedTag>&,
                                                                                                  const StateRepository<LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<NondeterministicTag, LiftedTag>>(SuccessorBuilder<NondeterministicTag, LiftedTag>&,
                                                                                                          const StateRepository<LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<NondeterministicTag, LiftedTag>>(SuccessorBuilder<NondeterministicTag, LiftedTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<ProbabilisticTag, LiftedTag>>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&,
                                                                                               const StateRepository<LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<ProbabilisticTag, LiftedTag>>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&,
                                                                                                       const StateRepository<LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<ProbabilisticTag, LiftedTag>>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<GeneralTag, LiftedTag>>(SuccessorBuilder<GeneralTag, LiftedTag>&,
                                                                                         const StateRepository<LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<GeneralTag, LiftedTag>>(SuccessorBuilder<GeneralTag, LiftedTag>&,
                                                                                                 const StateRepository<LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<GeneralTag, LiftedTag>>(SuccessorBuilder<GeneralTag, LiftedTag>&);

template SuccessorBuilder<NondeterministicTag, GroundTag>
StateRepository<GroundTag>::insert<NondeterministicTag>(SuccessorBuilder<NondeterministicTag, GroundTag>&);
template class Environment<NondeterministicTag, GroundTag>;
template SuccessorBuilder<NondeterministicTag, GroundTag>
Environment<NondeterministicTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template SuccessorBuilder<NondeterministicTag, GroundTag>
Environment<NondeterministicTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                              const TransitionVariantChildView<GroundTag>&);
template SuccessorBuilder<ProbabilisticTag, GroundTag> StateRepository<GroundTag>::insert<ProbabilisticTag>(SuccessorBuilder<ProbabilisticTag, GroundTag>&);
template class Environment<ProbabilisticTag, GroundTag>;
template SuccessorBuilder<ProbabilisticTag, GroundTag>
Environment<ProbabilisticTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template SuccessorBuilder<ProbabilisticTag, GroundTag>
Environment<ProbabilisticTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                           const TransitionVariantChildView<GroundTag>&);
template SuccessorBuilder<GeneralTag, GroundTag> StateRepository<GroundTag>::insert<GeneralTag>(SuccessorBuilder<GeneralTag, GroundTag>&);
template class Environment<GeneralTag, GroundTag>;
template std::optional<GeneralSuccessor<GroundTag>>
Environment<GeneralTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template std::optional<GeneralSuccessor<GroundTag>>
Environment<GeneralTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                     const TransitionVariantChildView<GroundTag>&);
template SuccessorBuilder<NondeterministicTag, LiftedTag>
StateRepository<LiftedTag>::insert<NondeterministicTag>(SuccessorBuilder<NondeterministicTag, LiftedTag>&);
template class Environment<NondeterministicTag, LiftedTag>;
template SuccessorBuilder<NondeterministicTag, LiftedTag>
Environment<NondeterministicTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<NondeterministicTag, LiftedTag>
Environment<NondeterministicTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                              const TransitionVariantChildView<LiftedTag>&);
template SuccessorBuilder<ProbabilisticTag, LiftedTag> StateRepository<LiftedTag>::insert<ProbabilisticTag>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&);
template class Environment<ProbabilisticTag, LiftedTag>;
template SuccessorBuilder<ProbabilisticTag, LiftedTag>
Environment<ProbabilisticTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<ProbabilisticTag, LiftedTag>
Environment<ProbabilisticTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                           const TransitionVariantChildView<LiftedTag>&);
template SuccessorBuilder<GeneralTag, LiftedTag> StateRepository<LiftedTag>::insert<GeneralTag>(SuccessorBuilder<GeneralTag, LiftedTag>&);
template class Environment<GeneralTag, LiftedTag>;
template std::optional<GeneralSuccessor<LiftedTag>>
Environment<GeneralTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template std::optional<GeneralSuccessor<LiftedTag>>
Environment<GeneralTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                     const TransitionVariantChildView<LiftedTag>&);

template SuccessorBuilder<DeterministicTag, GroundTag> StateRepository<GroundTag>::insert<DeterministicTag>(SuccessorBuilder<DeterministicTag, GroundTag>&);
template class Environment<DeterministicTag, GroundTag>;
template std::optional<SuccessorBuilder<DeterministicTag, GroundTag>>
Environment<DeterministicTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template std::optional<SuccessorBuilder<DeterministicTag, GroundTag>>
Environment<DeterministicTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                const TransitionLabel<GroundTag>&,
                                                                                ScheduleRecorder&);
template std::optional<SuccessorBuilder<DeterministicTag, GroundTag>>
Environment<DeterministicTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                           const TransitionVariantChildView<GroundTag>&);
template std::optional<SuccessorBuilder<DeterministicTag, GroundTag>>
Environment<DeterministicTag, GroundTag>::successor<TransitionVariantChildView<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                           const TransitionVariantChildView<GroundTag>&,
                                                                                           ScheduleRecorder&);
template SuccessorBuilder<DeterministicTag, LiftedTag> StateRepository<LiftedTag>::insert<DeterministicTag>(SuccessorBuilder<DeterministicTag, LiftedTag>&);
template class Environment<DeterministicTag, LiftedTag>;
template std::optional<SuccessorBuilder<DeterministicTag, LiftedTag>>
Environment<DeterministicTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template std::optional<SuccessorBuilder<DeterministicTag, LiftedTag>>
Environment<DeterministicTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                const TransitionLabel<LiftedTag>&,
                                                                                ScheduleRecorder&);
template std::optional<SuccessorBuilder<DeterministicTag, LiftedTag>>
Environment<DeterministicTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                           const TransitionVariantChildView<LiftedTag>&);
template std::optional<SuccessorBuilder<DeterministicTag, LiftedTag>>
Environment<DeterministicTag, LiftedTag>::successor<TransitionVariantChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                           const TransitionVariantChildView<LiftedTag>&,
                                                                                           ScheduleRecorder&);

}
