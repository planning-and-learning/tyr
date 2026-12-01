// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/planning/environments/successors/successors.hpp"

#include "../../nodes/metric.hpp"
#include "../../successors/outcome_distributions.hpp"
#include "check_repository.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/monitors/monitor_program.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/successors/environment.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/ground/successor_generator.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_label.hpp"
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
void require(const SuccessorGeneratorPtr<Kind>& generator,
             const StateRepositoryPtr<Kind>& repository,
             const AxiomEvaluatorPtr<Kind>& axiom_evaluator,
             const MonitorProgramPtr<Kind>& monitors)
{
    if (!generator || !repository || !axiom_evaluator || !monitors)
        throw std::invalid_argument(fmt::format(
            "Environment: the {} environment is made from a successor generator, a state repository, an axiom evaluator and a monitor program.",
            environment_name<E>()));
    if (repository->task() != generator->task() || axiom_evaluator->task() != generator->task() || monitors->task() != generator->task())
        throw std::invalid_argument(fmt::format(
            "Environment: the {} environment's successor generator, state repository, axiom evaluator and monitor program are not of one task.",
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
/// Calls `visit(label)` with each transition `node` offers that `filter` lets through, labels only (nothing is generated;
/// false stops): its applicable action bindings (an instantaneous action applied, a durative one started), then, in a
/// temporal task and unless the filter names an action, the end of each open action and the next timed initial literals
/// (whether those can happen is decided when they are generated). Whether every transition was visited.
template<TaskKind Kind, typename Visit>
bool for_each_label(SuccessorGenerator<Kind>& generator, const NodeBuilderView<Kind>& node, const ActionBindingFilter<Kind>& filter, const Visit& visit)
{
    const auto temporal = formalism::is_temporal(generator.task()->task());
    // Passed by reference (std::ref): a std::function of the lambda itself would allocate for its captures.
    const auto offer = [&](ActionBindingView<Kind> binding)
    {
        const auto starts = temporal && formalism::is_durative(action_of(binding));
        return visit(TransitionLabel<Kind> { starts ? TransitionKind::START : TransitionKind::APPLY, binding, 0, {} });
    };
    if (!generator.for_each_applicable_action_binding(node, filter, std::ref(offer)))
        return false;
    if (!temporal || filter.action.has_value())
        return true;

    const auto state = node.state().unpack();
    const auto open_count = static_cast<std::uint32_t>(state.timeline().open().size());
    for (std::uint32_t open = 0; open < open_count; ++open)
        if (!visit(TransitionLabel<Kind> { TransitionKind::END, std::nullopt, open, {} }))
            return false;
    return visit(TransitionLabel<Kind> { TransitionKind::TIMED_LITERAL, std::nullopt, 0, {} });
}

/// The labels of an enumeration kept past it (an arranged one generates after every label is known): a ground binding is
/// its interned row; a lifted one, borrowed only while it is enumerated, is copied into a row of its own.
template<TaskKind Kind>
struct KeptLabels
{
    using Row = urd::builder<ygg::Row<formalism::ActionVariant<LiftedTag>>, formalism::Repository>;

    std::vector<std::unique_ptr<Row>> rows;
    std::vector<TransitionLabel<Kind>> labels;

    void keep(const TransitionLabel<Kind>& label, const formalism::Repository& repository)
    {
        if constexpr (std::same_as<Kind, GroundTag>)
        {
            labels.push_back(label);
        }
        else
        {
            if (!label.binding.has_value())
            {
                labels.push_back(label);
            }
            else
            {
                auto& row = *rows.emplace_back(std::make_unique<Row>());
                row.relation = action_of(*label.binding);
                for (const auto value : label.binding->values())
                    row.values.push_back(value);
                labels.push_back(TransitionLabel<Kind> { label.kind, urd::resolve(row, repository), label.open, label.branch });
            }
        }
    }
};

/// Calls `expand(label)` with each transition of `node` the options let through, in the order they are found, or, where
/// the options arrange them, in the order `arrange` leaves (those it keeps). False from `expand` stops; whether the
/// enumeration ran to its end.
template<TaskKind Kind, typename Expand>
bool enumerate(SuccessorGenerator<Kind>& generator, const NodeBuilderView<Kind>& node, const SuccessorOptions<Kind>& options, const Expand& expand)
{
    if (!options.arrange)
        return for_each_label(generator, node, options, expand);

    // ponytail: buffers of the call's own; pooled in the generator if an arranged enumeration (a shuffled search) matters.
    auto kept = KeptLabels<Kind> {};
    const auto& repository = *generator.task()->repository();
    const auto keep = [&](const TransitionLabel<Kind>& label)
    {
        kept.keep(label, repository);
        return true;
    };
    if (!for_each_label(generator, node, options, keep))
        return false;

    auto order = std::vector<std::size_t>(kept.labels.size());
    std::iota(order.begin(), order.end(), std::size_t { 0 });
    options.arrange(std::span<const TransitionLabel<Kind>>(kept.labels), order);
    for (const auto position : order)
    {
        if (options.stop && options.stop())
            return false;
        if (!expand(kept.labels.at(position)))
            return false;
    }
    return true;
}

/// Whether `outcome`, its state closed under the axioms (a builder of `repository`), is valid: every open durative
/// action's over-all condition holds in it. Marks it failed otherwise.
template<TaskKind Kind, typename Outcome>
bool check_over_all(SuccessorGenerator<Kind>& generator, const MonitorProgram<Kind>& monitors, const StateRepository<Kind>& repository, Outcome& outcome)
{
    if (!generator.applicable(urd::resolve(urd::built(urd::built(outcome.node).state), repository), monitors))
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
/// Writes into `out` the successor of `node` by `transition` in environment E; whether the transition can happen.
template<EnvironmentTag E, TaskKind Kind>
bool write(const NodeBuilderView<Kind>& node, const TransitionLabel<Kind>& transition, SuccessorGenerator<Kind>& generator, const MonitorProgram<Kind>& monitors, SuccessorBuilder<E, Kind>& out)
{
    if (transition.kind == TransitionKind::INITIAL)
        throw std::invalid_argument("successor: the initial distribution follows no node (Environment::initial_successor).");
    generator.set_case(transition.branch);
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        if (transition.kind == TransitionKind::APPLY || transition.kind == TransitionKind::START)
            return generator.generate_successor(node, binding_of<Kind>(transition), monitors, out);
        else if (transition.kind == TransitionKind::END)
            return generator.generate_end_successor(node, transition.open, monitors, out);
        else
            return generator.generate_timed_literal_successor(node, monitors, out);
    }
    else
    {
        if (transition.kind == TransitionKind::APPLY || transition.kind == TransitionKind::START)
            generator.template generate_successor<E>(node, binding_of<Kind>(transition), monitors, out.builder);
        else if (transition.kind == TransitionKind::END)
            generator.template generate_end_successor<E>(node, transition.open, monitors, out.builder);
        else
            generator.template generate_timed_literal_successor<E>(node, monitors, out.builder);
        return has_outcomes(out.builder);
    }
}

/// Writes into `out` the successor of `node` by the stored transition `transition`; whether it can happen.
template<EnvironmentTag E, TaskKind Kind>
bool write(const NodeBuilderView<Kind>& node, const TransitionView<Kind>& transition, SuccessorGenerator<Kind>& generator, const MonitorProgram<Kind>& monitors, SuccessorBuilder<E, Kind>& out)
{
    const auto kind = transition.kind();
    auto sides = std::vector<std::uint8_t>();
    for (const auto side : transition.branch())
        sides.push_back(side);
    generator.set_case(sides);
    if (kind == TransitionKind::APPLY || kind == TransitionKind::START)
    {
        const auto binding = transition.binding();
        if (!binding.has_value())
            throw std::invalid_argument("successor: an application and a start have an action binding.");
        const auto row = urd::resolve(binding->index(), *generator.task()->repository());
        if constexpr (std::same_as<E, DeterministicTag>)
        {
            return generator.generate_successor(node, row, monitors, out);
        }
        else
        {
            generator.template generate_successor<E>(node, row, monitors, out.builder);
            return has_outcomes(out.builder);
        }
    }
    else
    {
        return write<E>(node, TransitionLabel<Kind> { kind, std::nullopt, transition.open(), std::move(sides) }, generator, monitors, out);
    }
}

/// The successor of `node` by `transition` in environment E, written into a new successor (a deterministic one's state a
/// builder of `repository`'s pool, its parent the node's state, its label `transition`).
template<EnvironmentTag E, TaskKind Kind, typename Transition>
SuccessorBuilder<E, Kind>
successor(SuccessorGenerator<Kind>& generator, const MonitorProgram<Kind>& monitors, const NodeBuilderView<Kind>& node, const Transition& transition, StateRepository<Kind>& repository);

/// A labeled node's label: a stored one (a label of the labeled node's own is stored first: StateRepository::insert).
template<EnvironmentTag E, TaskKind Kind>
SuccessorBuilder<E, Kind> successor(SuccessorGenerator<Kind>& generator,
                                    const MonitorProgram<Kind>& monitors,
                                    const NodeBuilderView<Kind>& node,
                                    const TransitionChildView<Kind>& transition,
                                    StateRepository<Kind>& repository)
{
    if (!std::holds_alternative<TransitionView<Kind>>(transition.form()))
        throw std::invalid_argument("successor: the transition is a labeled node's own, not stored: insert it first (StateRepository::insert).");
    return successor<E, Kind, TransitionView<Kind>>(generator, monitors, node, std::get<TransitionView<Kind>>(transition.form()), repository);
}

template<EnvironmentTag E, TaskKind Kind, typename Transition>
SuccessorBuilder<E, Kind>
successor(SuccessorGenerator<Kind>& generator, const MonitorProgram<Kind>& monitors, const NodeBuilderView<Kind>& node, const Transition& transition, StateRepository<Kind>& repository)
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
    const auto happens = write<E>(node, transition, generator, monitors, out);
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        if (!happens)
            out.state = nullptr;
    }
    return out;
}

/// Writes each case of `transition` (SymbolicCases: the side each condition over a value that depends on a duration not
/// fixed yet takes) by `write(label)`, its label's branch its sides, and calls `visit()` with each that happens (whether
/// it could: write's answer): the leaves of the tree of the transition's decisions, depth first, the case where none holds
/// first (the only one where it decides none). False from `visit` stops; whether every case was visited.
template<TaskKind Kind, typename Write, typename Visit>
bool for_each_case(SuccessorGenerator<Kind>& generator, const TransitionLabel<Kind>& transition, const Write& write, const Visit& visit)
{
    // Buffers drawn from the generator's pool (back with their capacity when the handle goes; a nested enumeration, from
    // `visit`, draws its own): the label's branch first, then the cases left to try.
    auto buffers = generator.case_buffers().make_handle();
    if (buffers->empty())
        buffers->emplace_back();
    auto labeled = TransitionLabel<Kind> { transition.kind, transition.binding, transition.open, std::move(buffers->front()) };
    labeled.branch.clear();
    const auto done = [&](bool result)
    {
        buffers->front() = std::move(labeled.branch);
        return result;
    };
    // The other leaves: the case's sides up to a decision past them, each with that decision holding (every one before it
    // as the case took it, none holding past its sides): buffers 1 to `pending`.
    auto pending = std::size_t { 0 };
    const auto add_cases_after = [&](std::size_t count)
    {
        for (auto last = count; last > labeled.branch.size(); --last)
        {
            if (buffers->size() <= pending + 1)
                buffers->emplace_back();
            auto& child = (*buffers)[++pending];
            child.assign(labeled.branch.begin(), labeled.branch.end());
            child.resize(last - 1, 0);
            child.push_back(1);
        }
    };
    auto happens = write(labeled);
    add_cases_after(generator.case_decisions());
    if (happens && !visit())
        return done(false);
    while (pending > 0)
    {
        const auto& next = (*buffers)[pending--];
        labeled.branch.assign(next.begin(), next.end());
        happens = write(labeled);
        add_cases_after(generator.case_decisions());
        if (happens && !visit())
            return done(false);
    }
    return done(true);
}

/// Calls `callback` with the successor of each transition of `node` that `options` let through and that can happen.
template<EnvironmentTag E, TaskKind Kind>
bool for_each_successor(SuccessorGenerator<Kind>& generator,
                        const MonitorProgram<Kind>& monitors,
                        const NodeBuilderView<Kind>& node,
                        const std::function<bool(SuccessorBuilder<E, Kind>&)>& callback,
                        const SuccessorOptions<Kind>& options)
{
    const auto& repository = node.context();
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        // One successor reused across the transitions (a callback that took its state gets a fresh one next), its changes'
        // buffers a delta drawn from the generator's buffers (its capacity kept across calls); its parent the node's
        // state, unpacked once.
        auto written = SuccessorBuilder<DeterministicTag, Kind> {};
        auto delta = generator.buffers().template draw<StateDelta>();
        std::swap(written.delta, *delta);
        const auto parent = node.state().unpack();
        const auto expand = [&](const TransitionLabel<Kind>& transition)
        {
            return for_each_case(
                generator,
                transition,
                [&](const TransitionLabel<Kind>& labeled)
                {
                    if (written.state == nullptr)
                        written.state = repository.state_builder();
                    written.state_repository = &repository;
                    written.parent = parent;
                    written.label = labeled;
                    written.closed = false;
                    return write<E>(node, labeled, generator, monitors, written);
                },
                [&] { return callback(written); });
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
        const auto expand = [&](const TransitionLabel<Kind>& transition)
        {
            return for_each_case(
                generator,
                transition,
                [&](const TransitionLabel<Kind>& labeled)
                {
                    written.closed = false;
                    return write<E>(node, labeled, generator, monitors, written);
                },
                [&] { return callback(written); });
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
                                                           const MonitorProgram<Kind>& monitors,
                                                           bool insert)
{
    check_repository(repository, node);
    auto result = std::vector<OwnedSuccessorBuilderView<E, Kind>> {};
    const auto expand = [&](SuccessorBuilder<E, Kind>& successor)
    {
        if (insert)
            repository.find(successor);
        axiom_evaluator.extend(successor);
        if (!generator.applicable(successor, monitors))
            return true;
        if (insert)
            result.emplace_back(repository.insert(successor).builder, &repository);
        else
            result.emplace_back(urd::take(successor.builder), &repository);
        return true;
    };
    for_each_successor<E>(generator, monitors, node, std::function<bool(SuccessorBuilder<E, Kind>&)>(std::cref(expand)), SuccessorOptions<Kind> {});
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
    // An outcome's metric reads its state closed under the axioms (is-violated reads its monitors' state formulas).
    if constexpr (!std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>>)
        detail::for_each_outcome<typename detail::environment_of<S>::type, Kind>(
            successor.builder,
            [&](auto& outcome)
            {
                auto& node = urd::built(outcome.node);
                const auto metric = evaluate_successor_metric(repository, urd::built(node.state), Accumulators { node.total_cost, node.total_time });
                node.metric = metric.value;
                node.metric_fixed = metric.fixed;
            });
    successor.closed = true;
}

namespace detail
{
namespace
{
/// Whether the transition that gave `successor` can happen (SuccessorGenerator::applicable, alike in both kinds).
template<TaskKind Kind, GeneratedSuccessor<Kind> S>
bool successor_applicable(SuccessorGenerator<Kind>& generator, const MonitorProgram<Kind>& monitors, S& successor)
{
    require_closed(successor, "SuccessorGenerator::applicable");
    const auto& repository = successor.repository();
    if constexpr (std::same_as<S, SuccessorBuilder<DeterministicTag, Kind>>)
    {
        return generator.applicable(StateBuilderView<Kind>(successor.state.get(), &repository), monitors);
    }
    else
    {
        auto any_valid = false;
        detail::for_each_outcome<typename detail::environment_of<S>::type, Kind>(successor.builder,
                                                                                 [&](auto& outcome)
                                                                                 {
                                                                                     if (detail::check_over_all(generator, monitors, repository, outcome))
                                                                                         any_valid = true;
                                                                                 });
        if (!any_valid)
            clear_outcomes(successor.builder);
        return any_valid;
    }
}
}
}

template<GeneratedSuccessor<GroundTag> S>
bool SuccessorGenerator<GroundTag>::applicable(S& successor, const MonitorProgram<GroundTag>& monitors)
{ return detail::successor_applicable<GroundTag>(*this, monitors, successor); }

template<GeneratedSuccessor<LiftedTag> S>
bool SuccessorGenerator<LiftedTag>::applicable(S& successor, const MonitorProgram<LiftedTag>& monitors)
{ return detail::successor_applicable<LiftedTag>(*this, monitors, successor); }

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
urd::index<Transition> StateRepository<Kind>::insert(const TransitionLabel<Kind>& transition)
{
    auto record = urd::data<Transition> {};
    record.kind = transition.kind;
    record.open = transition.open;
    for (const auto side : transition.branch)
        record.branch.push_back(side);
    if (transition.binding.has_value())
    {
        if constexpr (std::same_as<Kind, GroundTag>)
            record.binding = transition.binding->index();
        else
            record.binding = task()->repository()->insert(*transition.binding, formalism_builder()).first.index();
    }
    return this->insert(record).first.index();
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
    // Its label stored: its binding, where it holds one of its own, interned into the task's repository first.
    if (std::holds_alternative<urd::built_child<Transition, StateRepository<Kind>>>(kept.label))
    {
        auto& label = urd::built(kept.label);
        using Row = ygg::Row<formalism::ActionVariant<LiftedTag>>;
        if (label.binding.has_value() && !std::holds_alternative<urd::key_t<Row>>(*label.binding))
        {
            auto& binding = *label.binding;
            auto scratch = builders().template scratch<Row>();
            binding = task()->repository()->insert(urd::child_record(binding, *scratch)).first;
        }
        auto scratch = builders().template scratch<Transition>();
        kept.label = this->insert(urd::child_record(kept.label, *scratch)).first.index();
    }
    return SuccessorBuilder<E, Kind> { urd::take(kept), this, true };
}

template<TaskKind Kind>
Environment<DeterministicTag, Kind>::Environment(SuccessorGeneratorPtr<Kind> successor_generator,
                                                 StateRepositoryPtr<Kind> state_repository,
                                                 AxiomEvaluatorPtr<Kind> axiom_evaluator,
                                                 MonitorProgramPtr<Kind> monitors) :
    m_successor_generator(std::move(successor_generator)),
    m_state_repository(std::move(state_repository)),
    m_axiom_evaluator(std::move(axiom_evaluator)),
    m_monitors(std::move(monitors))
{ detail::require<DeterministicTag>(m_successor_generator, m_state_repository, m_axiom_evaluator, m_monitors); }

template<TaskKind Kind>
bool Environment<DeterministicTag, Kind>::enumerate(const NodeBuilderView<Kind>& node,
                                                    const std::function<bool(SuccessorBuilder<DeterministicTag, Kind>&)>& visit,
                                                    const SuccessorOptions<Kind>& options)
{
    check_repository(*m_state_repository, node);
    return detail::for_each_successor<DeterministicTag>(*m_successor_generator, *m_monitors, node, visit, options);
}

template<TaskKind Kind>
template<typename Transition>
SuccessorBuilder<DeterministicTag, Kind> Environment<DeterministicTag, Kind>::successor(const NodeBuilderView<Kind>& node, const Transition& transition)
{ return detail::successor<DeterministicTag>(*m_successor_generator, *m_monitors, node, transition, *m_state_repository); }

template<NatureEnvironment E, TaskKind Kind>
Environment<E, Kind>::Environment(SuccessorGeneratorPtr<Kind> successor_generator,
                                  StateRepositoryPtr<Kind> state_repository,
                                  AxiomEvaluatorPtr<Kind> axiom_evaluator,
                                  MonitorProgramPtr<Kind> monitors) :
    m_successor_generator(std::move(successor_generator)),
    m_state_repository(std::move(state_repository)),
    m_axiom_evaluator(std::move(axiom_evaluator)),
    m_monitors(std::move(monitors))
{ detail::require<E>(m_successor_generator, m_state_repository, m_axiom_evaluator, m_monitors); }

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
    start_successor(out.builder, repository, urd::data<Transition>(TransitionKind::INITIAL, {}, 0, std::span<const std::uint8_t> {}));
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
                return accumulators;
            },
            [] { return true; });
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
{ return detail::successors<E>(*m_successor_generator, node, *m_state_repository, *m_axiom_evaluator, *m_monitors, insert); }

template<NatureEnvironment E, TaskKind Kind>
bool Environment<E, Kind>::enumerate(const NodeBuilderView<Kind>& node,
                                     const std::function<bool(SuccessorBuilder<E, Kind>&)>& visit,
                                     const SuccessorOptions<Kind>& options)
{
    check_repository(*m_state_repository, node);
    return detail::for_each_successor<E>(*m_successor_generator, *m_monitors, node, visit, options);
}

template<NatureEnvironment E, TaskKind Kind>
template<typename Transition>
SuccessorBuilder<E, Kind> Environment<E, Kind>::successor(const NodeBuilderView<Kind>& node, const Transition& transition)
{ return detail::successor<E>(*m_successor_generator, *m_monitors, node, transition, *m_state_repository); }

template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<DeterministicTag, GroundTag>>(SuccessorBuilder<DeterministicTag, GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<DeterministicTag, GroundTag>>(SuccessorBuilder<DeterministicTag, GroundTag>&, const MonitorProgram<GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<DeterministicTag, GroundTag>>(SuccessorBuilder<DeterministicTag, GroundTag>&);
template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<NondeterministicTag, GroundTag>>(SuccessorBuilder<NondeterministicTag, GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<NondeterministicTag, GroundTag>>(SuccessorBuilder<NondeterministicTag, GroundTag>&, const MonitorProgram<GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<NondeterministicTag, GroundTag>>(SuccessorBuilder<NondeterministicTag, GroundTag>&);
template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<ProbabilisticTag, GroundTag>>(SuccessorBuilder<ProbabilisticTag, GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<ProbabilisticTag, GroundTag>>(SuccessorBuilder<ProbabilisticTag, GroundTag>&, const MonitorProgram<GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<ProbabilisticTag, GroundTag>>(SuccessorBuilder<ProbabilisticTag, GroundTag>&);
template void AxiomEvaluator<GroundTag>::extend<SuccessorBuilder<GeneralTag, GroundTag>>(SuccessorBuilder<GeneralTag, GroundTag>&);
template bool SuccessorGenerator<GroundTag>::applicable<SuccessorBuilder<GeneralTag, GroundTag>>(SuccessorBuilder<GeneralTag, GroundTag>&, const MonitorProgram<GroundTag>&);
template void StateRepository<GroundTag>::find<SuccessorBuilder<GeneralTag, GroundTag>>(SuccessorBuilder<GeneralTag, GroundTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<DeterministicTag, LiftedTag>>(SuccessorBuilder<DeterministicTag, LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<DeterministicTag, LiftedTag>>(SuccessorBuilder<DeterministicTag, LiftedTag>&, const MonitorProgram<LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<DeterministicTag, LiftedTag>>(SuccessorBuilder<DeterministicTag, LiftedTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<NondeterministicTag, LiftedTag>>(SuccessorBuilder<NondeterministicTag, LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<NondeterministicTag, LiftedTag>>(SuccessorBuilder<NondeterministicTag, LiftedTag>&, const MonitorProgram<LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<NondeterministicTag, LiftedTag>>(SuccessorBuilder<NondeterministicTag, LiftedTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<ProbabilisticTag, LiftedTag>>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<ProbabilisticTag, LiftedTag>>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&, const MonitorProgram<LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<ProbabilisticTag, LiftedTag>>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&);
template void AxiomEvaluator<LiftedTag>::extend<SuccessorBuilder<GeneralTag, LiftedTag>>(SuccessorBuilder<GeneralTag, LiftedTag>&);
template bool SuccessorGenerator<LiftedTag>::applicable<SuccessorBuilder<GeneralTag, LiftedTag>>(SuccessorBuilder<GeneralTag, LiftedTag>&, const MonitorProgram<LiftedTag>&);
template void StateRepository<LiftedTag>::find<SuccessorBuilder<GeneralTag, LiftedTag>>(SuccessorBuilder<GeneralTag, LiftedTag>&);

template SuccessorBuilder<NondeterministicTag, GroundTag>
StateRepository<GroundTag>::insert<NondeterministicTag>(SuccessorBuilder<NondeterministicTag, GroundTag>&);
template class Environment<NondeterministicTag, GroundTag>;
template SuccessorBuilder<NondeterministicTag, GroundTag>
Environment<NondeterministicTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template SuccessorBuilder<NondeterministicTag, GroundTag>
Environment<NondeterministicTag, GroundTag>::successor<TransitionView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionView<GroundTag>&);
template SuccessorBuilder<NondeterministicTag, GroundTag>
Environment<NondeterministicTag, GroundTag>::successor<TransitionChildView<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                       const TransitionChildView<GroundTag>&);
template SuccessorBuilder<ProbabilisticTag, GroundTag> StateRepository<GroundTag>::insert<ProbabilisticTag>(SuccessorBuilder<ProbabilisticTag, GroundTag>&);
template class Environment<ProbabilisticTag, GroundTag>;
template SuccessorBuilder<ProbabilisticTag, GroundTag>
Environment<ProbabilisticTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template SuccessorBuilder<ProbabilisticTag, GroundTag>
Environment<ProbabilisticTag, GroundTag>::successor<TransitionView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionView<GroundTag>&);
template SuccessorBuilder<ProbabilisticTag, GroundTag>
Environment<ProbabilisticTag, GroundTag>::successor<TransitionChildView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionChildView<GroundTag>&);
template SuccessorBuilder<GeneralTag, GroundTag> StateRepository<GroundTag>::insert<GeneralTag>(SuccessorBuilder<GeneralTag, GroundTag>&);
template class Environment<GeneralTag, GroundTag>;
template SuccessorBuilder<GeneralTag, GroundTag> Environment<GeneralTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                                                           const TransitionLabel<GroundTag>&);
template SuccessorBuilder<GeneralTag, GroundTag> Environment<GeneralTag, GroundTag>::successor<TransitionView<GroundTag>>(const NodeBuilderView<GroundTag>&,
                                                                                                                          const TransitionView<GroundTag>&);
template SuccessorBuilder<GeneralTag, GroundTag>
Environment<GeneralTag, GroundTag>::successor<TransitionChildView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionChildView<GroundTag>&);
template SuccessorBuilder<NondeterministicTag, LiftedTag>
StateRepository<LiftedTag>::insert<NondeterministicTag>(SuccessorBuilder<NondeterministicTag, LiftedTag>&);
template class Environment<NondeterministicTag, LiftedTag>;
template SuccessorBuilder<NondeterministicTag, LiftedTag>
Environment<NondeterministicTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<NondeterministicTag, LiftedTag>
Environment<NondeterministicTag, LiftedTag>::successor<TransitionView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionView<LiftedTag>&);
template SuccessorBuilder<NondeterministicTag, LiftedTag>
Environment<NondeterministicTag, LiftedTag>::successor<TransitionChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                       const TransitionChildView<LiftedTag>&);
template SuccessorBuilder<ProbabilisticTag, LiftedTag> StateRepository<LiftedTag>::insert<ProbabilisticTag>(SuccessorBuilder<ProbabilisticTag, LiftedTag>&);
template class Environment<ProbabilisticTag, LiftedTag>;
template SuccessorBuilder<ProbabilisticTag, LiftedTag>
Environment<ProbabilisticTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<ProbabilisticTag, LiftedTag>
Environment<ProbabilisticTag, LiftedTag>::successor<TransitionView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionView<LiftedTag>&);
template SuccessorBuilder<ProbabilisticTag, LiftedTag>
Environment<ProbabilisticTag, LiftedTag>::successor<TransitionChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionChildView<LiftedTag>&);
template SuccessorBuilder<GeneralTag, LiftedTag> StateRepository<LiftedTag>::insert<GeneralTag>(SuccessorBuilder<GeneralTag, LiftedTag>&);
template class Environment<GeneralTag, LiftedTag>;
template SuccessorBuilder<GeneralTag, LiftedTag> Environment<GeneralTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                                                           const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<GeneralTag, LiftedTag> Environment<GeneralTag, LiftedTag>::successor<TransitionView<LiftedTag>>(const NodeBuilderView<LiftedTag>&,
                                                                                                                          const TransitionView<LiftedTag>&);
template SuccessorBuilder<GeneralTag, LiftedTag>
Environment<GeneralTag, LiftedTag>::successor<TransitionChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionChildView<LiftedTag>&);

template urd::index<Transition> StateRepository<GroundTag>::insert(const TransitionLabel<GroundTag>&);
template urd::index<Transition> StateRepository<LiftedTag>::insert(const TransitionLabel<LiftedTag>&);
template class Environment<DeterministicTag, GroundTag>;
template SuccessorBuilder<DeterministicTag, GroundTag>
Environment<DeterministicTag, GroundTag>::successor<TransitionLabel<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionLabel<GroundTag>&);
template SuccessorBuilder<DeterministicTag, GroundTag>
Environment<DeterministicTag, GroundTag>::successor<TransitionView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionView<GroundTag>&);
template SuccessorBuilder<DeterministicTag, GroundTag>
Environment<DeterministicTag, GroundTag>::successor<TransitionChildView<GroundTag>>(const NodeBuilderView<GroundTag>&, const TransitionChildView<GroundTag>&);
template class Environment<DeterministicTag, LiftedTag>;
template SuccessorBuilder<DeterministicTag, LiftedTag>
Environment<DeterministicTag, LiftedTag>::successor<TransitionLabel<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionLabel<LiftedTag>&);
template SuccessorBuilder<DeterministicTag, LiftedTag>
Environment<DeterministicTag, LiftedTag>::successor<TransitionView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionView<LiftedTag>&);
template SuccessorBuilder<DeterministicTag, LiftedTag>
Environment<DeterministicTag, LiftedTag>::successor<TransitionChildView<LiftedTag>>(const NodeBuilderView<LiftedTag>&, const TransitionChildView<LiftedTag>&);

}
