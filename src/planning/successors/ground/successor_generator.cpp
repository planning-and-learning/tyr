// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/ground/successor_generator.hpp"

#include "../../metric.hpp"
#include "../outcome_distributions.hpp"
#include "../temporal_transitions.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_index.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/action_executor.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/ground/match_tree/match_tree.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{
using Source = NodeBuilderView<GroundTag>;
using Builder = urd::builder<State<GroundTag>, StateRepository<GroundTag>>;
using Bindings = urd::Store<urd::sequence<formalism::ActionRowView>>;

void validate_task(const TaskPtr<GroundTag>& task, const AxiomEvaluator<GroundTag>& axiom_evaluator)
{
    if (axiom_evaluator.task() != task)
        throw std::invalid_argument("SuccessorGenerator: axiom evaluator belongs to a different task.");
}

void validate_task(const TaskPtr<GroundTag>& task, const Source& node)
{
    if (node.context().task() != task)
        throw std::invalid_argument("SuccessorGenerator: state belongs to a different task.");
}

}

struct SuccessorGenerator<GroundTag>::Impl
{
    using ActionBindingMap = urd::Store<urd::map<formalism::ActionRowView, formalism::ActionView<GroundTag>>>;
    using ActionMatchTrees = urd::Store<urd::map<formalism::ActionView<LiftedTag>, match_tree::MatchTreePtr<formalism::Action<GroundTag>>>>;
    using MatchTree = match_tree::MatchTree<formalism::Action<GroundTag>>;

    struct Definition
    {
        explicit Definition(TaskPtr<GroundTag> task);

        TaskPtr<GroundTag> task;
        match_tree::MatchTreePtr<formalism::Action<GroundTag>> action_match_tree_prototype;
        ActionMatchTrees schema_match_tree_prototypes;
        ActionBindingMap action_binding_to_ground_action;
        /// What the task asks of an environment (task_features); temporal: its transitions keep a temporal network.
        TaskFeatures features;
    };

    struct Evaluator
    {
        explicit Evaluator(const Definition& definition);

        match_tree::MatchTreePtr<formalism::Action<GroundTag>> action_match_tree;
        ActionMatchTrees schema_match_trees;
        formalism::ActionViewList<GroundTag> applicable_actions;
        ActionExecutor executor;
        StateDelta successor_delta;
        urd::data<ygg::Row<formalism::Action<LiftedTag>>> checked_binding;
        GroundOutcomeDistributions outcome_distributions;
        Happening happening;
        TemporalStepper stepper;
        bool scheduled = true;
    };

    explicit Impl(TaskPtr<GroundTag> task) : definition(std::make_shared<Definition>(std::move(task))), evaluator(*definition) {}

    explicit Impl(std::shared_ptr<const Definition> definition_) : definition(std::move(definition_)), evaluator(*this->definition) {}

    MatchTree& schema_match_tree(formalism::ActionView<LiftedTag> action)
    {
        const auto it = evaluator.schema_match_trees.find(action);
        // Repository indices can collide across independent factories.
        if (it == evaluator.schema_match_trees.end() || &action.context() != &it->first.context())
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to the task domain.");
        return *it->second;
    }

    /// The match tree of the action schema, or of all actions.
    MatchTree& match_tree(std::optional<formalism::ActionView<LiftedTag>> action) { return action ? schema_match_tree(*action) : *evaluator.action_match_tree; }

    template<typename Objects>
    ActionBindingResult try_get_applicable_action_binding(const Source& node, formalism::ActionView<LiftedTag> action, Objects objects);

    template<typename Callback>
    bool for_each_applicable_action(const Source& node, MatchTree& tree, Callback&& callback)
    {
        return for_each_applicable_action(node, tree, [](auto) { return true; }, std::forward<Callback>(callback), [] { return false; });
    }

    template<typename Accept, typename Callback, typename Stop>
    bool for_each_applicable_action(const Source& node, MatchTree& tree, Accept accept, Callback callback, Stop stop)
    {
        if (stop())
            return false;
        const auto source_state = node.state().unpack();
        const auto state_context = state_context_of(node, source_state);
        tree.generate(state_context, evaluator.applicable_actions);
        for (const auto action : evaluator.applicable_actions)
        {
            if (stop())
                return false;
            if (!accept(action))
                continue;
            assert(is_applicable(action.condition(), state_context));
            if (!evaluator.executor.is_applicable_if_fires(action, state_context))
                continue;
            assert(evaluator.executor.is_applicable(action, state_context));
            if (!callback(action))
                return false;
        }
        return true;
    }

    /// Validates the arguments of generating successors of `node` into `storage`, and gives the match tree of the action
    /// schema, or of all actions.
    template<typename Storage>
    MatchTree& prepare(const Source& node,
                       std::optional<formalism::ActionView<LiftedTag>> action,
                       const Storage& storage,
                       const AxiomEvaluator<GroundTag>& axiom_evaluator)
    {
        validate(node, storage, axiom_evaluator);
        return match_tree(action);
    }

    template<typename Storage>
    void validate(const Source& node, const Storage& storage, const AxiomEvaluator<GroundTag>& axiom_evaluator) const
    {
        validate_task(definition->task, node);
        validate_storage(definition->task, node, storage);
        validate_task(definition->task, axiom_evaluator);
    }

    /// The ground action a binding names (an interned row: its ground action; a row being built: the ground action of its
    /// interned row, invalid_argument if there is none).
    template<formalism::ActionRowViewConcept Binding>
    formalism::ActionView<GroundTag> ground_action_of(Binding binding)
    {
        if constexpr (std::same_as<Binding, formalism::ActionRowView>)
        {
            const auto found = definition->action_binding_to_ground_action.find(binding);
            if (found == definition->action_binding_to_ground_action.end())
                throw std::invalid_argument("SuccessorGenerator: the binding is no ground action of the task.");
            return found->second;
        }
        else
        {
            // A row being built names a ground action of the task by its values: its interned row's.
            auto& scratch = evaluator.checked_binding;
            scratch.relation = action_of(binding).index();
            scratch.values.clear();
            for (const auto value : binding.values())
                scratch.values.push_back(value);
            const auto row = definition->task->repository()->find(scratch);
            if (!row)
                throw std::invalid_argument("SuccessorGenerator: the binding is no ground action of the task.");
            return ground_action_of(*row);
        }
    }

    /// The core: writes the successor of `node` by `action` into `out_state`, without axiom closure. An action with several
    /// outcomes or happenings has no single successor state.
    ygg::float_t generate(const Source& node, formalism::ActionView<GroundTag> action, Builder& out_state, StateDelta& out_delta)
    {
        if (action.temporal_part().has_value())
            throw std::logic_error("SuccessorGenerator: a durative action in a task that is not temporal (it declares neither :durative-actions nor "
                                   ":timed-initial-literals).");
        const auto source_state = node.state().unpack();
        const auto state_context = state_context_of(node, source_state);
        return evaluator.executor.apply_action_unregistered(state_context, action, out_state, out_delta);
    }

    std::shared_ptr<const Definition> definition;
    Evaluator evaluator;
};

SuccessorGenerator<GroundTag>::Impl::Definition::Definition(TaskPtr<GroundTag> task_) :
    task(std::move(task_)),
    action_match_tree_prototype(match_tree::MatchTree<formalism::Action<GroundTag>>::create(
        formalism::ActionViewList<GroundTag>(task->task().ground_actions().begin(), task->task().ground_actions().end()),
        task->repository())),
    action_binding_to_ground_action(),
    features(task_features(*task))
{
    auto schema_actions = urd::Store<urd::map<formalism::ActionView<LiftedTag>, formalism::ActionViewList<GroundTag>>> {};
    for (const auto action : task->task().domain().actions())
        schema_actions.try_emplace(action);
    for (const auto action : task->task().ground_actions())
    {
        action_binding_to_ground_action.emplace(action.row(), action);
        schema_actions.at(action.action()).push_back(action);
    }
    for (auto& [schema, actions] : schema_actions)
        schema_match_tree_prototypes.emplace(schema, match_tree::MatchTree<formalism::Action<GroundTag>>::create(std::move(actions), task->repository()));
}

SuccessorGenerator<GroundTag>::Impl::Evaluator::Evaluator(const Definition& definition) :
    action_match_tree(definition.action_match_tree_prototype->make_worker()),
    applicable_actions(),
    executor()
{
    for (const auto& [schema, tree] : definition.schema_match_tree_prototypes)
        schema_match_trees.emplace(schema, tree->make_worker());
}

SuccessorGenerator<GroundTag>::SuccessorGenerator(TaskPtr<GroundTag> task, const ygg::ExecutionContextPtr& execution_context) :
    m_impl(std::make_unique<Impl>(std::move(task)))
{ static_cast<void>(execution_context); }

SuccessorGenerator<GroundTag>::SuccessorGenerator(std::unique_ptr<Impl> impl) noexcept : m_impl(std::move(impl)) {}

SuccessorGeneratorPtr<GroundTag> SuccessorGenerator<GroundTag>::create(TaskPtr<GroundTag> task, const ygg::ExecutionContextPtr& execution_context)
{ return SuccessorGeneratorPtr<GroundTag>(new SuccessorGenerator<GroundTag>(std::move(task), execution_context)); }

SuccessorGenerator<GroundTag>::~SuccessorGenerator() = default;

SuccessorGeneratorPtr<GroundTag> SuccessorGenerator<GroundTag>::make_worker(const ygg::ExecutionContextPtr& execution_context) const
{
    static_cast<void>(execution_context);
    return SuccessorGeneratorPtr<GroundTag>(new SuccessorGenerator<GroundTag>(std::make_unique<Impl>(m_impl->definition)));
}

template<typename Objects>
ActionBindingResult
SuccessorGenerator<GroundTag>::Impl::try_get_applicable_action_binding(const Source& node, formalism::ActionView<LiftedTag> action, Objects objects)
{
    const auto& task = definition->task;
    validate_task(task, node);
    schema_match_tree(action);
    if (objects.size() != action.arity())
        throw std::invalid_argument("SuccessorGenerator::check_action_binding(...): object count does not match action arity.");

    const auto indices = objects.base();
    const auto& source_repository = objects.context();
    const auto& target_repository = *task->repository();
    if (!std::ranges::all_of(indices, [&](const auto& value) { return source_repository.contains(value); })
        || !std::ranges::all_of(indices, [&](const auto& value) { return target_repository.contains(value); }))
        return { ActionBindingStatus::INAPPLICABLE, std::nullopt };
    if (!std::ranges::all_of(objects, [&](const auto& value) { return target_repository.contains(value); }))
        throw std::invalid_argument("SuccessorGenerator::check_action_binding(...): object does not belong to the task repository.");

    const auto constants = task->task().domain().constants();
    const auto task_objects = task->task().objects();
    const auto by_index = [](const auto view) { return view.index(); };
    for (const auto object : indices)
        if (!std::ranges::binary_search(constants, object, {}, by_index) && !std::ranges::binary_search(task_objects, object, {}, by_index))
            return { ActionBindingStatus::INAPPLICABLE, std::nullopt };

    auto& scratch = evaluator.checked_binding;
    scratch.relation = action.index();
    scratch.values.clear();
    for (const auto object : indices)
        scratch.values.push_back(object.value);
    const auto binding = task->repository()->find(scratch);
    if (!binding)
        return { ActionBindingStatus::INAPPLICABLE, std::nullopt };
    const auto found = definition->action_binding_to_ground_action.find(*binding);
    if (found == definition->action_binding_to_ground_action.end())
        return { ActionBindingStatus::INAPPLICABLE, std::nullopt };
    const auto source_state = node.state().unpack();
    const auto state = state_context_of(node, source_state);
    if (!evaluator.executor.is_applicable(found->second, state))
        return { ActionBindingStatus::INAPPLICABLE, std::nullopt };
    return { ActionBindingStatus::APPLICABLE, binding };
}

template<formalism::ActionRowViewConcept Binding>
ActionBindingStatus SuccessorGenerator<GroundTag>::check_action_binding(const Source& node, Binding binding)
{ return m_impl->try_get_applicable_action_binding(node, action_of(binding), binding.template resolve<formalism::Object>()).status; }

void SuccessorGenerator<GroundTag>::validate_action_binding(ActionBindingView<GroundTag> binding)
{
    const auto& repository = *m_impl->definition->task->repository();
    if (!repository.contains(binding))
        throw std::invalid_argument("SuccessorGenerator: action binding does not belong to the task repository.");
    // Bindings in the grounded task already have validated schemas and objects.
    if (m_impl->definition->action_binding_to_ground_action.contains(binding))
        return;
    const auto action = binding.relation();
    m_impl->schema_match_tree(action);
    const auto objects = binding.template resolve<formalism::Object>();
    if (objects.size() != action.arity())
        throw std::invalid_argument("SuccessorGenerator: object count does not match action arity.");
    if (!std::ranges::all_of(objects, [&](const auto& value) { return repository.contains(value); }))
        throw std::invalid_argument("SuccessorGenerator: object does not belong to the task repository.");
}

bool SuccessorGenerator<GroundTag>::for_each_applicable_action_binding(const Source& node,
                                                                       const ActionBindingFilter<GroundTag>& filter,
                                                                       const std::function<bool(ActionBindingView<GroundTag>)>& callback)
{
    validate_task(m_impl->definition->task, node);
    auto& tree = filter.action.has_value() ? m_impl->schema_match_tree(*filter.action) : *m_impl->evaluator.action_match_tree;
    return m_impl->for_each_applicable_action(
        node,
        tree,
        [&](const auto candidate) { return !filter.accept || filter.accept(candidate.row()); },
        [&](const auto candidate) { return callback(candidate.row()); },
        [&] { return filter.stop && filter.stop(); });
}

formalism::ActionView<GroundTag> SuccessorGenerator<GroundTag>::ground_action(formalism::ActionRowView binding) const
{
    const auto it = m_impl->definition->action_binding_to_ground_action.find(binding);
    assert(it != m_impl->definition->action_binding_to_ground_action.end() && "Ground action binding not found.");
    return it->second;
}

const TaskPtr<GroundTag>& SuccessorGenerator<GroundTag>::task() const noexcept { return m_impl->definition->task; }

TaskFeatures SuccessorGenerator<GroundTag>::features() const noexcept { return m_impl->definition->features; }

namespace
{
using GroundStateBuilder = urd::builder<State<GroundTag>, StateRepository<GroundTag>>;

/// The reads of the choices (their conditions and their outcomes' effects' conditions, nested ones too).
template<typename Choices>
void add_choice_reads(Choices choices, Happening& happening)
{
    for (const auto choice : choices)
    {
        add_reads(choice.condition(), happening.reads, happening.numeric_reads);
        for (const auto outcome : choice.outcomes())
        {
            for (const auto effect : outcome.effects())
                add_reads(effect.condition(), happening.reads, happening.numeric_reads);
            add_choice_reads(outcome.choices(), happening);
        }
    }
}

/// The reads of effects (their conditions: evaluated, whether they fire or not).
template<typename Effects>
void add_effect_reads(Effects effects, Happening& happening)
{
    for (const auto effect : effects)
        add_reads(effect.condition(), happening.reads, happening.numeric_reads);
}

/// Whether every open durative action's over-all condition holds in `state` (an outcome's).
template<typename Generator>
bool over_all_conditions_hold(Generator& generator, const StateBuilderView<GroundTag>& state)
{
    const auto& task = *state.context().task();
    const auto context = StateContext<GroundTag>(task, state, ygg::float_t { 0 });
    return std::ranges::all_of(context.temporal_storage().parts().open,
                               [&](const OpenAction& open)
                               {
                                   const auto action = generator.ground_action(urd::resolve(open.action, *task.repository()));
                                   return is_applicable(running_temporal_part(action).over_all(), context);
                               });
}

/// Writes into `out` the successor of `node` by the happening labeled `label`: each joint outcome of `set` applies `effects`
/// and its picks, then adds the happening to the temporal parts (`happening`'s reads given, its writes the effects fired),
/// its outcome filled by `make(apply, outcome, valid)`; failed where the temporal network becomes inconsistent or an open
/// over-all condition does not hold. Under (minimize (total-time)), the metric is the makespan.
template<typename Impl, typename Make, typename Out>
void ground_transition(Impl& impl,
                       const NodeBuilderView<GroundTag>& node,
                       const StateContext<GroundTag>& state_context,
                       const urd::data<Transition>& label,
                       std::span<const formalism::ConditionalEffectListView<GroundTag>> effects,
                       OutcomeRange set,
                       const TemporalStepper::Kind& temporal,
                       Make make,
                       Out& out)
{
    auto& evaluator = impl.evaluator;
    const auto time_metric = minimizes_total_time(*node.context().task());
    write_successor(
        out,
        node.context(),
        label,
        evaluator.outcome_distributions,
        set,
        [&](std::span<const formalism::OutcomeView<GroundTag>> picks) { return evaluator.executor.is_applicable_if_fires(effects, picks, state_context); },
        [&](std::span<const formalism::OutcomeView<GroundTag>> picks, auto& outcome)
        {
            return make(
                [&](GroundStateBuilder& state)
                {
                    const auto auxiliary_value = evaluator.executor.apply_effects_unregistered(state_context, effects, picks, state, evaluator.successor_delta);
                    auto& happening = evaluator.happening;
                    happening.writes.clear();
                    happening.numeric_writes.clear();
                    evaluator.executor.fired_writes(happening.writes, happening.numeric_writes);
                    auto makespan = time_metric ? node.metric() : ygg::float_t { 0 };
                    evaluator.scheduled =
                        !impl.definition->features.temporal || evaluator.stepper.add(state.temporal_storage.parts, happening, temporal, makespan);
                    return time_metric ? std::max(auxiliary_value, makespan) : auxiliary_value;
                },
                outcome,
                [&evaluator] { return evaluator.scheduled; });
        });
}

/// The successor of applying the instantaneous `action`, or of starting the durative `action` (none if its duration is not
/// a nonnegative number).
template<typename Impl, typename Make, typename Out>
void action_transition(Impl& impl, const NodeBuilderView<GroundTag>& node, formalism::ActionView<GroundTag> action, Make make, Out& out)
{
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    auto& distributions = impl.evaluator.outcome_distributions;
    auto& happening = impl.evaluator.happening;
    distributions.clear();
    happening.clear();
    add_reads(action.condition(), happening.reads, happening.numeric_reads);
    add_effect_reads(action.effects(), happening);
    add_choice_reads(action.choices(), happening);
    const auto effects = std::array { action.effects() };
    const auto row = action.row();
    auto temporal = TemporalStepper::Kind {};
    auto label = urd::data<Transition>(TransitionKind::APPLY, urd::flat_optional<ActionRowKey>(row.index()), 0);

    if (const auto temporal_part = action.temporal_part(); temporal_part.has_value())
    {
        label.kind = TransitionKind::START;
        const auto [min_duration, max_duration] = duration_bounds(temporal_part->min_durations(),
                                                                  temporal_part->strict_min_durations(),
                                                                  temporal_part->max_durations(),
                                                                  temporal_part->strict_max_durations(),
                                                                  state_context);
        if (!TemporalBound::admits(min_duration, max_duration))
        {
            start_successor(out, node.context(), label);
            return;
        }
        temporal = TemporalStepper::Kind { TransitionKind::START, 0, row.index(), min_duration, max_duration, 0 };
        add_reads(temporal_part->over_all(), happening.over_all, happening.numeric_over_all);
    }
    const auto set = build_ground_choices(distributions, action.choices(), state_context);
    ground_transition(impl, node, state_context, label, effects, set, temporal, make, out);
}

/// The successor of ending the open durative action at position `open` (none if its end condition does not hold): its end
/// effects and choices apply, and it reads its over-all condition up to here.
template<typename Generator, typename Impl, typename Make, typename Out>
void end_transition(Generator& generator, Impl& impl, const NodeBuilderView<GroundTag>& node, std::uint32_t open, Make make, Out& out)
{
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    const auto& task = *node.context().task();
    const auto row = urd::resolve(state_context.temporal_storage().parts().open[open].action, *task.repository());
    const auto label = urd::data<Transition>(TransitionKind::END, urd::flat_optional<ActionRowKey>(row.index()), open);
    const auto temporal_part = running_temporal_part(generator.ground_action(row));
    if (!is_applicable(temporal_part.end_condition(), state_context))
    {
        start_successor(out, node.context(), label);
        return;
    }

    auto& distributions = impl.evaluator.outcome_distributions;
    auto& happening = impl.evaluator.happening;
    distributions.clear();
    happening.clear();
    add_reads(temporal_part.end_condition(), happening.reads, happening.numeric_reads);
    add_reads(temporal_part.over_all(), happening.reads, happening.numeric_reads);
    add_effect_reads(temporal_part.end_effects(), happening);
    add_choice_reads(temporal_part.end_choices(), happening);
    const auto effects = std::array { temporal_part.end_effects() };
    const auto set = build_ground_choices(distributions, temporal_part.end_choices(), state_context);
    const auto [end_min, end_max] = duration_bounds(temporal_part.end_min_durations(),
                                                    temporal_part.end_strict_min_durations(),
                                                    temporal_part.end_max_durations(),
                                                    temporal_part.end_strict_max_durations(),
                                                    state_context);
    if (!TemporalBound::admits(end_min, end_max))
    {
        start_successor(out, node.context(), label);
        return;
    }
    auto temporal = TemporalStepper::Kind {};
    temporal.kind = TransitionKind::END;
    temporal.open = open;
    temporal.end_min_duration = end_min;
    temporal.end_max_duration = end_max;
    ground_transition(impl, node, state_context, label, effects, set, temporal, make, out);
}

/// Fills an outcome by writing the applied state into a state builder of `node`'s repository (not closed under the axioms).
inline auto building(const NodeBuilderView<GroundTag>& node)
{
    return [&node](auto apply, auto& outcome, auto scheduled) { return build_outcome(node, outcome, apply, scheduled); };
}

/// Fills a deterministic successor (its single outcome) by writing the applied state into its state builder.
inline auto writing(StateDelta& delta)
{
    return [&delta](auto apply, auto& out, auto scheduled) { return write_outcome(out, delta, apply, scheduled); };
}
}

bool SuccessorGenerator<GroundTag>::applicable(const StateBuilderView<GroundTag>& state) { return over_all_conditions_hold(*this, state); }

StateDelta& SuccessorGenerator<GroundTag>::scratch_delta() noexcept { return m_scratch_delta; }

template<formalism::ActionRowViewConcept Binding>
bool SuccessorGenerator<GroundTag>::generate_successor(const Source& node, Binding binding, SuccessorBuilder<DeterministicTag, GroundTag>& out)
{
    validate_task(m_impl->definition->task, node);
    const auto action = m_impl->ground_action_of(binding);
    if (!m_impl->definition->features.temporal)
    {
        out.auxiliary_value = m_impl->generate(node, action, *out.state, out.delta);
        return true;
    }
    auto written = DeterministicOutcome<GroundTag> { &out, false };
    action_transition(*m_impl, node, action, writing(m_impl->evaluator.successor_delta), written);
    return written.written;
}

bool SuccessorGenerator<GroundTag>::generate_end_successor(const Source& node, std::uint32_t open, SuccessorBuilder<DeterministicTag, GroundTag>& out)
{
    validate_task(m_impl->definition->task, node);
    auto written = DeterministicOutcome<GroundTag> { &out, false };
    end_transition(*this, *m_impl, node, open, writing(m_impl->evaluator.successor_delta), written);
    return written.written;
}

bool SuccessorGenerator<GroundTag>::generate_timed_literal_successor(const Source& node, SuccessorBuilder<DeterministicTag, GroundTag>& out)
{
    validate_task(m_impl->definition->task, node);
    auto written = DeterministicOutcome<GroundTag> { &out, false };
    timed_literal_transition(m_impl->evaluator, node, writing(m_impl->evaluator.successor_delta), written);
    return written.written;
}

template<NatureEnvironment E, formalism::ActionRowViewConcept Binding>
void SuccessorGenerator<GroundTag>::generate_successor(const Source& node,
                                                       Binding binding,
                                                       urd::builder<Successor<E, GroundTag>, StateRepository<GroundTag>>& out)
{
    validate_task(m_impl->definition->task, node);
    action_transition(*m_impl, node, m_impl->ground_action_of(binding), building(node), out);
}

template<NatureEnvironment E>
void SuccessorGenerator<GroundTag>::generate_end_successor(const Source& node,
                                                           std::uint32_t open,
                                                           urd::builder<Successor<E, GroundTag>, StateRepository<GroundTag>>& out)
{
    validate_task(m_impl->definition->task, node);
    end_transition(*this, *m_impl, node, open, building(node), out);
}

template<NatureEnvironment E>
void SuccessorGenerator<GroundTag>::generate_timed_literal_successor(const Source& node, urd::builder<Successor<E, GroundTag>, StateRepository<GroundTag>>& out)
{
    validate_task(m_impl->definition->task, node);
    timed_literal_transition(m_impl->evaluator, node, building(node), out);
}

template ActionBindingStatus SuccessorGenerator<GroundTag>::check_action_binding(const Source& node, formalism::ActionRowView binding);
template ActionBindingStatus SuccessorGenerator<GroundTag>::check_action_binding(const Source& node, formalism::ActionRowBuilderView binding);
template bool
SuccessorGenerator<GroundTag>::generate_successor(const Source& node, formalism::ActionRowView binding, SuccessorBuilder<DeterministicTag, GroundTag>& out);
template bool SuccessorGenerator<GroundTag>::generate_successor(const Source& node,
                                                                formalism::ActionRowBuilderView binding,
                                                                SuccessorBuilder<DeterministicTag, GroundTag>& out);

template void SuccessorGenerator<GroundTag>::generate_successor<NondeterministicTag, formalism::ActionRowView>(
    const Source& node,
    formalism::ActionRowView binding,
    urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<NondeterministicTag, formalism::ActionRowBuilderView>(
    const Source& node,
    formalism::ActionRowBuilderView binding,
    urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_end_successor<NondeterministicTag>(
    const Source& node,
    std::uint32_t open,
    urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_timed_literal_successor<NondeterministicTag>(
    const Source& node,
    urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<ProbabilisticTag, formalism::ActionRowView>(
    const Source& node,
    formalism::ActionRowView binding,
    urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<ProbabilisticTag, formalism::ActionRowBuilderView>(
    const Source& node,
    formalism::ActionRowBuilderView binding,
    urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void
SuccessorGenerator<GroundTag>::generate_end_successor<ProbabilisticTag>(const Source& node,
                                                                        std::uint32_t open,
                                                                        urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_timed_literal_successor<ProbabilisticTag>(
    const Source& node,
    urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<GeneralTag, formalism::ActionRowView>(
    const Source& node,
    formalism::ActionRowView binding,
    urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<GeneralTag, formalism::ActionRowBuilderView>(
    const Source& node,
    formalism::ActionRowBuilderView binding,
    urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);
template void
SuccessorGenerator<GroundTag>::generate_end_successor<GeneralTag>(const Source& node,
                                                                  std::uint32_t open,
                                                                  urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);
template void
SuccessorGenerator<GroundTag>::generate_timed_literal_successor<GeneralTag>(const Source& node,
                                                                            urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);

}
