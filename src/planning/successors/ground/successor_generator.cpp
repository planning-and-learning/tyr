// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/successor_buffers.hpp"
#include "tyr/planning/successors/ground/successor_generator.hpp"

#include "../../nodes/metric.hpp"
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
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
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
#include "tyr/planning/monitors/monitor_program.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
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
    using ActionBindingMap = urd::Store<urd::map<formalism::ActionRowView, formalism::ActionVariantView<GroundTag>>>;
    using ActionMatchTrees = urd::Store<urd::map<formalism::ActionVariantView<LiftedTag>, match_tree::MatchTreePtr<formalism::ActionVariant<GroundTag>>>>;
    using MatchTree = match_tree::MatchTree<formalism::ActionVariant<GroundTag>>;

    struct Definition
    {
        explicit Definition(TaskPtr<GroundTag> task);

        TaskPtr<GroundTag> task;
        match_tree::MatchTreePtr<formalism::ActionVariant<GroundTag>> action_match_tree_prototype;
        ActionMatchTrees schema_match_tree_prototypes;
        ActionBindingMap action_binding_to_ground_action;
        /// Whether the task is temporal (formalism::is_temporal): its transitions keep a temporal network.
        bool temporal;
        /// The numeric constraints of the ground axioms of a temporal task: a successor with values that depend on durations
        /// not fixed yet decides each that reads one (split_axiom_conditions).
        std::vector<formalism::BooleanOperatorView<GroundTag>> axiom_constraints;
    };

    struct Evaluator
    {
        explicit Evaluator(const Definition& definition);

        Evaluator(const Evaluator&) = delete;
        Evaluator& operator=(const Evaluator&) = delete;
        Evaluator(Evaluator&&) = delete;
        Evaluator& operator=(Evaluator&&) = delete;
        ~Evaluator() = default;

        match_tree::MatchTreePtr<formalism::ActionVariant<GroundTag>> action_match_tree;
        ActionMatchTrees schema_match_trees;
        formalism::ActionVariantViewList<GroundTag> applicable_actions;
        ActionExecutor executor;
        StateDelta successor_delta;
        GroundOutcomeDistributions outcome_distributions;
        Happening happening;
        TemporalStepper stepper;
        bool scheduled = true;
        /// The scope a transition evaluates through where values may depend on durations, the one the monitor and
        /// applicable read through, and the solver that checks a new state's constraints over durations.
        SymbolicScope scope;
        SymbolicScope monitor_scope;
        /// The scope a successor's axiom conditions are decided through (split_axiom_conditions).
        SymbolicScope axiom_scope;
        Z3Solver solver;
        /// The program the solver decides (a successor's timeline's).
        ScheduleProgram program;
        /// The case of the transition being generated (its scopes split through it), and the one the next takes (its
        /// sides).
        SymbolicCases cases;
        std::vector<std::uint8_t> case_sides;
        /// The monitor program the call being made steps (its caller's: MonitorsInUse); none between calls.
        const MonitorProgram<GroundTag>* monitors = nullptr;
        /// The buffers it draws while it writes successors.
        SuccessorBuffers buffers;
        /// A start's enabled timed effects; an end's (those its start enabled).
        urd::Store<urd::sequence<EnabledEffect>> start_enabled;
        urd::Store<urd::sequence<formalism::ConditionalEffectView<GroundTag>>> end_enabled;
    };

    explicit Impl(TaskPtr<GroundTag> task) : definition(std::make_shared<Definition>(std::move(task))), evaluator(*definition) {}

    explicit Impl(std::shared_ptr<const Definition> definition_) : definition(std::move(definition_)), evaluator(*this->definition) {}

    MatchTree& schema_match_tree(formalism::ActionVariantView<LiftedTag> action)
    {
        const auto it = evaluator.schema_match_trees.find(action);
        // Repository indices can collide across independent factories.
        if (it == evaluator.schema_match_trees.end() || &action.context() != &it->first.context())
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to the task domain.");
        return *it->second;
    }

    /// The match tree of the action schema, or of all actions.
    MatchTree& match_tree(std::optional<formalism::ActionVariantView<LiftedTag>> action) { return action ? schema_match_tree(*action) : *evaluator.action_match_tree; }

    template<typename Objects>
    ActionBindingResult try_get_applicable_action_binding(const Source& node, formalism::ActionVariantView<LiftedTag> action, Objects objects);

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
        auto state_context = state_context_of(node, source_state);
        // Where values may depend on durations, a constraint over them may hold (the transition commits it): assumed.
        if (definition->temporal)
        {
            const auto& parts = urd::record(state_context.timeline());
            evaluator.monitor_scope.begin(parts);
            evaluator.monitor_scope.set_duration(parts, DurationPosition(static_cast<DurationPosition::value_type>(parts.durations.size())), std::nullopt);
            state_context = state_context.with_symbolic(evaluator.monitor_scope, Assume {});
        }
        tree.generate(state_context, evaluator.applicable_actions);
        for (const auto action : evaluator.applicable_actions)
        {
            if (stop())
                return false;
            if (!accept(action))
                continue;
            assert(is_applicable(formalism::condition_of(action), state_context));
            // Where values may depend on durations, an effect fires in some cases only: the transition checks each case's.
            if (!definition->temporal)
            {
                if (!evaluator.executor.is_applicable_if_fires(action, state_context))
                    continue;
                assert(evaluator.executor.is_applicable(action, state_context));
            }
            if (!callback(action))
                return false;
        }
        return true;
    }

    /// Validates the arguments of generating successors of `node` into `storage`, and gives the match tree of the action
    /// schema, or of all actions.
    template<typename Storage>
    MatchTree& prepare(const Source& node,
                       std::optional<formalism::ActionVariantView<LiftedTag>> action,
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
    formalism::ActionVariantView<GroundTag> ground_action_of(Binding binding)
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
            auto checked = evaluator.buffers.draw<urd::data<ygg::Row<formalism::ActionVariant<LiftedTag>>>>();
            auto& lookup = *checked;
            lookup.relation = action_of(binding).index();
            lookup.values.clear();
            for (const auto value : binding.values())
                lookup.values.push_back(value);
            const auto row = definition->task->repository()->find(lookup);
            if (!row)
                throw std::invalid_argument("SuccessorGenerator: the binding is no ground action of the task.");
            return ground_action_of(*row);
        }
    }

    /// The core: writes the successor of `node` by `action` into `out_state`, without axiom closure. An action with several
    /// outcomes or happenings has no single successor state.
    Accumulators generate(const Source& node, formalism::ActionVariantView<GroundTag> action, Builder& out_state, StateDelta& out_delta)
    {
        if (formalism::is_durative(action))
            throw std::logic_error("SuccessorGenerator: a durative action in a task that is not temporal (it declares neither :durative-actions nor "
                                   ":timed-initial-literals).");
        const auto source_state = node.state().unpack();
        const auto state_context = state_context_of(node, source_state);
        const auto accumulators = evaluator.executor.apply_action_unregistered(state_context, action, out_state, out_delta);
        evaluator.scheduled = monitor_successor(
            state_context,
            TransitionKind::APPLY,
            out_state,
            [&](urd::flat_vector<urd::index<formalism::Object>>& /*objects*/) { return std::optional(action); },
            *evaluator.monitors,
            evaluator.cases,
            evaluator.buffers,
            nullptr);
        return accumulators;
    }

    /// The ground action of an action binding (SuccessorGenerator::ground_action).
    [[nodiscard]] formalism::ActionVariantView<GroundTag> ground_action(formalism::ActionRowView binding) const
    { return definition->action_binding_to_ground_action.at(binding); }

    std::shared_ptr<const Definition> definition;
    Evaluator evaluator;
};

SuccessorGenerator<GroundTag>::Impl::Definition::Definition(TaskPtr<GroundTag> task_) :
    task(std::move(task_)),
    action_match_tree_prototype(match_tree::MatchTree<formalism::ActionVariant<GroundTag>>::create(
        formalism::ActionVariantViewList<GroundTag>(task->task().ground_actions().begin(), task->task().ground_actions().end()),
        task->repository())),
    action_binding_to_ground_action(),
    temporal(formalism::is_temporal(task->task()))
{
    if (temporal)
        for (const auto axiom : task->task().ground_axioms())
            for (const auto constraint : axiom.body().numeric_constraints())
                axiom_constraints.push_back(constraint);
    auto schema_actions = urd::Store<urd::map<formalism::ActionVariantView<LiftedTag>, formalism::ActionVariantViewList<GroundTag>>> {};
    for (const auto action : task->task().domain().actions())
        schema_actions.try_emplace(action);
    for (const auto action : task->task().ground_actions())
    {
        const auto row = formalism::row_of(action);
        action_binding_to_ground_action.emplace(row, action);
        schema_actions.at(row.relation()).push_back(action);
    }
    for (auto& [schema, actions] : schema_actions)
        schema_match_tree_prototypes.emplace(schema, match_tree::MatchTree<formalism::ActionVariant<GroundTag>>::create(std::move(actions), task->repository()));
}

SuccessorGenerator<GroundTag>::Impl::Evaluator::Evaluator(const Definition& definition) :
    action_match_tree(definition.action_match_tree_prototype->make_worker()),
    applicable_actions(),
    executor()
{
    for (const auto& [schema, tree] : definition.schema_match_tree_prototypes)
        schema_match_trees.emplace(schema, tree->make_worker());
    stepper.set_ordered(has_constraints(*definition.task));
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
SuccessorGenerator<GroundTag>::Impl::try_get_applicable_action_binding(const Source& node, formalism::ActionVariantView<LiftedTag> action, Objects objects)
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

    auto checked = evaluator.buffers.draw<urd::data<ygg::Row<formalism::ActionVariant<LiftedTag>>>>();
    auto& lookup = *checked;
    lookup.relation = action.index();
    lookup.values.clear();
    for (const auto object : indices)
        lookup.values.push_back(object.value);
    const auto binding = task->repository()->find(lookup);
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
        [&](const auto candidate) { return !filter.accept || filter.accept(formalism::row_of(candidate)); },
        [&](const auto candidate) { return callback(formalism::row_of(candidate)); },
        [&] { return filter.stop && filter.stop(); });
}

formalism::ActionVariantView<GroundTag> SuccessorGenerator<GroundTag>::ground_action(formalism::ActionRowView binding) const
{
    const auto it = m_impl->definition->action_binding_to_ground_action.find(binding);
    assert(it != m_impl->definition->action_binding_to_ground_action.end() && "Ground action binding not found.");
    return it->second;
}

const TaskPtr<GroundTag>& SuccessorGenerator<GroundTag>::task() const noexcept { return m_impl->definition->task; }


namespace
{
using GroundStateBuilder = urd::builder<State<GroundTag>, StateRepository<GroundTag>>;

/// The reads of the choices (their conditions and their outcomes' effects' conditions, nested ones too).
template<typename Choices>
void add_choice_reads(Choices choices, Happening& happening)
{
    for (const auto element : choices)
        urd::visit_view(element,
                        [&](auto choice)
                        {
                            add_reads(choice.condition(), happening.reads, happening.numeric_reads);
                            for (const auto outcome : choice.outcomes())
                            {
                                for (const auto effect : outcome.effects())
                                    add_reads(effect.condition(), happening.reads, happening.numeric_reads);
                                add_choice_reads(outcome.choices(), happening);
                            }
                        });
}

/// The set of distributions of the choices `choices(owner)` (an action's, or a durative action's at its end; Record: the
/// record whose environment they are of) that fire in `state`, and their reads; a unit set where its environment has none.
template<typename Record, typename Owner, typename Choices, typename Distributions>
auto choice_set(Owner owner, Choices choices, Distributions& distributions, Happening& happening, const StateContext<GroundTag>& state)
{
    if constexpr (formalism::has_nature_choices<Record>)
    {
        add_choice_reads(choices(owner), happening);
        return build_ground_choices(distributions, choices(owner), state);
    }
    else
        return distributions.unit();
}

/// The reads of effects (their conditions: evaluated, whether they fire or not).
template<typename Effects>
void add_effect_reads(Effects effects, Happening& happening)
{
    for (const auto effect : effects)
        add_reads(effect.condition(), happening.reads, happening.numeric_reads);
}

/// Whether every open durative action's over-all condition holds in `state` (an outcome's, closed under the axioms):
/// what depends on a duration not fixed yet as its happenings committed it; and, where it is new (not found registered)
/// and has constraints over durations the network does not decide, whether some schedule meets them (the solver).
template<typename Impl>
bool over_all_conditions_hold(Impl& impl, const StateBuilderView<GroundTag>& state)
{
    auto& evaluator = impl.evaluator;
    const auto& task = *state.context().task();
    auto context = StateContext<GroundTag>(task, state);
    const auto& parts = urd::record(context.timeline());
    const auto scoped = impl.definition->temporal;
    if (scoped)
    {
        evaluator.monitor_scope.begin(parts);
        context = context.with_symbolic(evaluator.monitor_scope, Assume {});
    }
    for (const auto& open : parts.open)
    {
        if (scoped)
            evaluator.monitor_scope.set_duration(parts, open.duration, std::nullopt);
        const auto action = impl.ground_action(urd::resolve(open.action, *task.repository()));
        if (!with_running_durative_action(action, [&](auto part) { return is_applicable(part.over_all(), context); }))
            return false;
    }
    if (scoped && !parts.constraints.empty() && state.pack().index().is_none())
    {
        evaluator.program.assign(parts);
        return evaluator.solver.satisfiable(evaluator.program);
    }
    return true;
}

/// What the open actions' over-all conditions require of the successor `state` whose temporal part is `parts` (the
/// stepper's monitor): the parts of them over values that depend on durations committed (false where one is decided
/// false); and the timed effects whose over-all part fails in it disabled.
template<typename Impl>
bool monitor_open_actions(Impl& impl, const StateRepository<GroundTag>& repository, const GroundStateBuilder& state, TimelineBuilder& parts)
{
    const auto scoped = impl.definition->temporal;
    if (!scoped && parts.enabled.empty())
        return true;
    auto& evaluator = impl.evaluator;
    const auto& task = *impl.definition->task;
    const auto context = StateContext<GroundTag>(repository, state);
    auto& scope = evaluator.monitor_scope;
    // The over-all conditions' constraints committed; a timed effect's over-all part split on the transition's cases.
    auto splitting = context;
    if (scoped)
    {
        scope.begin(parts);
        const auto committing = context.with_symbolic(scope, Commit {});
        splitting = context.with_symbolic(scope, Split { &evaluator.cases });
        for (const auto& open : parts.open)
        {
            scope.set_duration(parts, open.duration, std::nullopt);
            const auto action = impl.ground_action(urd::resolve(open.action, *task.repository()));
            if (!with_running_durative_action(action, [&](auto part) { return is_applicable(part.over_all().numeric_constraints(), committing); }))
                return false;
        }
    }
    const auto removed = std::ranges::remove_if(parts.enabled,
                                                [&](const EnabledEffect& enabled)
                                                {
                                                    const auto open =
                                                        std::ranges::find_if(parts.open, [&](const OpenAction& each) { return each.start == enabled.start; });
                                                    if (scoped)
                                                        scope.set_duration(parts, open->duration, std::nullopt);
                                                    return !with_running_durative_action(
                                                        impl.ground_action(urd::resolve(open->action, *task.repository())),
                                                        [&](auto part) { return is_applicable(part.timed_effect_over_all_conditions()[enabled.effect.value], splitting); });
                                                });
    parts.enabled.erase(removed.begin(), removed.end());
    if (scoped)
        scope.write_into(parts);
    return true;
}

/// Decides each axiom condition over a value of the successor `state` that depends on a duration not fixed yet as the
/// transition's case says (Split): its side a constraint of the state, so that its derived atoms follow
/// (AxiomEvaluator::extend, at a schedule of the state). Nothing where the state has no such value.
template<typename Impl>
void split_axiom_conditions(Impl& impl, const StateRepository<GroundTag>& repository, GroundStateBuilder& state)
{
    auto& parts = state.timeline;
    if (impl.definition->axiom_constraints.empty() || parts.values.empty())
        return;
    auto& scope = impl.evaluator.axiom_scope;
    scope.begin(parts);
    const auto splitting = StateContext<GroundTag>(repository, state).with_symbolic(scope, Split { &impl.evaluator.cases });
    for (const auto constraint : impl.definition->axiom_constraints)
        static_cast<void>(is_applicable(constraint, splitting));
    scope.write_into(parts);
}

/// Writes into `out` the successor of `node` by the happening labeled `label`: each joint outcome of `set` applies `effects`,
/// the enabled timed effects `enabled` and its picks, then adds the happening to the temporal parts (`happening`'s reads
/// given, its writes the effects fired), its outcome filled by `make(apply, outcome, valid)`; failed where the temporal
/// network becomes inconsistent or an open over-all condition does not hold. The total-time it accumulates is the
/// makespan; values that depend on durations not fixed yet, and the constraints the happening commits, go into its
/// temporal part (through the state context's symbolic scope, where it has one).
template<typename Impl, typename Make, typename Out>
void ground_transition(Impl& impl,
                       const NodeBuilderView<GroundTag>& node,
                       const StateContext<GroundTag>& state_context,
                       const urd::data<Transition>& label,
                       std::span<const formalism::ConditionalEffectListView<GroundTag>> effects,
                       std::span<const formalism::ConditionalEffectView<GroundTag>> enabled,
                       OutcomeRange set,
                       const TemporalStepper::Kind& temporal,
                       Make make,
                       Out& out)
{
    auto& evaluator = impl.evaluator;
    auto* scope = state_context.symbolic();
    const auto mark = scope != nullptr ? scope->mark() : SymbolicScope::Mark {};
    write_successor(
        out,
        node.context(),
        label,
        evaluator.outcome_distributions,
        set,
        [&](std::span<const formalism::ConditionalEffectListView<GroundTag>> picks)
        { return evaluator.executor.is_applicable_if_fires(effects, enabled, picks, state_context); },
        [&](std::span<const formalism::ConditionalEffectListView<GroundTag>> picks, auto& outcome)
        {
            return make(
                [&](GroundStateBuilder& state)
                {
                    if (scope != nullptr)
                        scope->rewind(mark);
                    auto accumulators = evaluator.executor.apply_effects_unregistered(state_context, effects, enabled, picks, state, evaluator.successor_delta);
                    if (scope != nullptr)
                    {
                        scope->write_into(state.timeline);
                        // A successor's values that its parent had are decided in it already (its constraints).
                        if (scope->wrote())
                            split_axiom_conditions(impl, node.context(), state);
                    }
                    auto& happening = evaluator.happening;
                    happening.writes.clear();
                    happening.numeric_writes.clear();
                    evaluator.executor.fired_writes(happening.writes, happening.numeric_writes);
                    evaluator.scheduled =
                        monitor_successor(
                            state_context,
                            label.kind,
                            state,
                            [&](urd::flat_vector<urd::index<formalism::Object>>& /*objects*/)
                            {
                                if (!label.binding.has_value())
                                    return std::optional<formalism::ActionVariantView<GroundTag>>();
                                return std::optional(impl.ground_action(urd::resolve(label.binding.value(), *impl.definition->task->repository())));
                            },
                            *evaluator.monitors,
                            evaluator.cases,
                            evaluator.buffers,
                            impl.definition->temporal ? &evaluator.stepper : nullptr)
                        && (!impl.definition->temporal
                            || evaluator.stepper.add(state.timeline,
                                                     happening,
                                                     temporal,
                                                     accumulators,
                                                     [&](TimelineBuilder& parts) { return monitor_open_actions(impl, node.context(), state, parts); }));
                    return accumulators;
                },
                outcome,
                [&evaluator] { return evaluator.scheduled; });
        });
}

/// action_transition of the action or durative action `concrete` (V: its view).
template<typename Impl, typename V, typename Make, typename Out>
void concrete_action_transition(Impl& impl, const NodeBuilderView<GroundTag>& node, V concrete, Make make, Out& out)
{
    auto& evaluator = impl.evaluator;
    const auto source_state = node.state().unpack();
    auto state_context = state_context_of(node, source_state);
    const auto& parent_parts = urd::record(state_context.timeline());
    const auto scoped = impl.definition->temporal;
    auto& scope = evaluator.scope;
    evaluator.cases.begin(evaluator.case_sides);
    // Its conditions' constraints committed; its effects' conditions (a timed effect's start part too) split on the
    // transition's cases.
    auto committing = state_context;
    auto splitting = state_context;
    if (scoped)
    {
        scope.begin(parent_parts);
        committing = state_context.with_symbolic(scope, Commit {});
        splitting = state_context.with_symbolic(scope, Split { &evaluator.cases });
    }
    auto& distributions = evaluator.outcome_distributions;
    auto& happening = evaluator.happening;
    distributions.clear();
    happening.clear();
    using Record = typename urd::view_kind<V>::type;
    const auto action = formalism::instantaneous_of(concrete);
    add_reads(action.condition(), happening.reads, happening.numeric_reads);
    add_effect_reads(action.effects(), happening);
    const auto effects = std::array { action.effects() };
    const auto row = action.row();
    auto temporal = TemporalStepper::Kind {};
    auto label =
        urd::data<Transition>(TransitionKind::APPLY, urd::flat_optional<ActionRowKey>(row.index()), 0, std::span<const std::uint8_t>(evaluator.case_sides));
    evaluator.start_enabled.clear();

    if constexpr (formalism::is_durative_action_record<Record>)
    {
        const auto& temporal_part = concrete;
        label.kind = TransitionKind::START;
        const auto variable = DurationPosition(static_cast<DurationPosition::value_type>(parent_parts.durations.size()));
        if (scoped)
            scope.set_duration(parent_parts, variable, std::nullopt);
        const auto [min_duration, max_duration] = duration_bounds(
            temporal_part.min_durations(),
            temporal_part.strict_min_durations(),
            temporal_part.max_durations(),
            temporal_part.strict_max_durations(),
            [&](formalism::FunctionExpressionView<GroundTag> bound) { return evaluate<SymbolicNodePosition>(bound, committing); },
            committing.symbolic());
        if (!formalism::Bound::admits(min_duration, max_duration))
        {
            start_successor(out, node.context(), label);
            return;
        }
        if (scoped)
            scope.set_duration(parent_parts, variable, formalism::Bound::point(min_duration, max_duration));
        temporal = TemporalStepper::Kind { TransitionKind::START, 0, row.index(), min_duration, max_duration, 0 };
        add_reads(temporal_part.over_all(), happening.over_all, happening.numeric_over_all);
        // Its timed effects whose start part holds now are enabled (whether one over a value that depends on a duration
        // holds is the case's).
        const auto starts = temporal_part.timed_effect_start_conditions();
        for (std::ptrdiff_t i = 0; i < std::ssize(starts); ++i)
        {
            add_reads(starts[i], happening.reads, happening.numeric_reads);
            add_reads(temporal_part.timed_effect_over_all_conditions()[i], happening.over_all, happening.numeric_over_all);
            if (is_applicable(starts[i], splitting))
                evaluator.start_enabled.push_back(EnabledEffect { Timepoint(0), TimedEffectPosition(static_cast<TimedEffectPosition::value_type>(i)), 0, 0 });
        }
        temporal.enabled = std::span<const EnabledEffect>(evaluator.start_enabled);
    }
    if (scoped)
    {
        // The condition's numeric constraints, the match tree assumed where they read values that depend on durations.
        if (!is_applicable(action.condition().numeric_constraints(), committing))
        {
            start_successor(out, node.context(), label);
            return;
        }
    }
    const auto set = choice_set<Record>(action, [](auto owner) { return owner.choices(); }, distributions, happening, splitting);
    ground_transition(impl, node, splitting, label, effects, std::span<const formalism::ConditionalEffectView<GroundTag>> {}, set, temporal, make, out);
}

/// The successor of applying the instantaneous `action`, or of starting the durative `action` (none if its duration is not
/// a nonnegative number). Where values may depend on durations, its condition's numeric constraints are committed
/// through a symbolic scope (?duration the new duration variable, fixed where its bounds fix it), its timed effects whose
/// start part holds are enabled, and its effects write such values.
template<typename Impl, typename Make, typename Out>
void action_transition(Impl& impl, const NodeBuilderView<GroundTag>& node, formalism::ActionVariantView<GroundTag> action, Make make, Out& out)
{ std::visit([&](auto concrete) { concrete_action_transition(impl, node, concrete, make, out); }, action.variant()); }

/// The successor of ending the open durative action at position `open` (none if its end condition does not hold): its end
/// effects, the timed effects its start enabled and its choices apply, and it reads its over-all condition up to here.
/// ?duration is its duration variable (fixed where its bounds and those at its end fix it).
template<typename Generator, typename Impl, typename Make, typename Out>
void end_transition(Generator& generator, Impl& impl, const NodeBuilderView<GroundTag>& node, std::uint32_t open, Make make, Out& out)
{
    auto& evaluator = impl.evaluator;
    const auto source_state = node.state().unpack();
    auto state_context = state_context_of(node, source_state);
    const auto& task = *node.context().task();
    const auto& parent_parts = urd::record(state_context.timeline());
    const auto& open_action = parent_parts.open[open];
    const auto row = urd::resolve(open_action.action, *task.repository());
    const auto label =
        urd::data<Transition>(TransitionKind::END, urd::flat_optional<ActionRowKey>(row.index()), open, std::span<const std::uint8_t>(evaluator.case_sides));
    with_running_durative_action(generator.ground_action(row),
                                 [&](auto temporal_part)
                                 {
        const auto scoped = impl.definition->temporal;
        auto& scope = evaluator.scope;
        evaluator.cases.begin(evaluator.case_sides);
        // Its end's conditions' constraints committed; its effects' conditions split on the transition's cases.
        auto committing = state_context;
        auto splitting = state_context;
        if (scoped)
        {
            scope.begin(parent_parts);
            committing = state_context.with_symbolic(scope, Commit {});
            splitting = state_context.with_symbolic(scope, Split { &evaluator.cases });
            scope.set_duration(parent_parts, open_action.duration, std::nullopt);
        }
        const auto [end_min, end_max] = duration_bounds(
            temporal_part.end_min_durations(),
            temporal_part.end_strict_min_durations(),
            temporal_part.end_max_durations(),
            temporal_part.end_strict_max_durations(),
            [&](formalism::FunctionExpressionView<GroundTag> bound) { return evaluate<SymbolicNodePosition>(bound, committing); },
            committing.symbolic());
        const auto min_duration = formalism::Bound::tighter_lower(open_action.min_duration, end_min);
        const auto max_duration = formalism::Bound::tighter_upper(open_action.max_duration, end_max);
        if (!formalism::Bound::admits(end_min, end_max) || !formalism::Bound::admits(min_duration, max_duration))
        {
            start_successor(out, node.context(), label);
            return;
        }
        if (scoped)
            scope.set_duration(parent_parts, open_action.duration, formalism::Bound::point(min_duration, max_duration));
        if (!is_applicable(temporal_part.end_condition(), committing))
        {
            start_successor(out, node.context(), label);
            return;
        }

        auto& distributions = evaluator.outcome_distributions;
        auto& happening = evaluator.happening;
        distributions.clear();
        happening.clear();
        add_reads(temporal_part.end_condition(), happening.reads, happening.numeric_reads);
        add_reads(temporal_part.over_all(), happening.reads, happening.numeric_reads);
        add_effect_reads(temporal_part.end_effects(), happening);
        // The timed effects its start enabled (and their over-all parts, read up to here).
        evaluator.end_enabled.clear();
        for (const auto& enabled : parent_parts.enabled)
            if (enabled.start == open_action.start)
            {
                const auto effect = temporal_part.timed_effects()[enabled.effect.value];
                evaluator.end_enabled.push_back(effect);
                add_reads(effect.condition(), happening.reads, happening.numeric_reads);
                add_reads(temporal_part.timed_effect_over_all_conditions()[enabled.effect.value], happening.reads, happening.numeric_reads);
            }
        const auto effects = std::array { temporal_part.end_effects() };
        using Record = typename urd::view_kind<decltype(temporal_part)>::type;
        const auto set = choice_set<Record>(temporal_part, [](auto owner) { return owner.end_choices(); }, distributions, happening, splitting);
        auto temporal = TemporalStepper::Kind {};
        temporal.kind = TransitionKind::END;
        temporal.open = open;
        temporal.end_min_duration = end_min;
        temporal.end_max_duration = end_max;
        ground_transition(impl,
                          node,
                          splitting,
                          label,
                          effects,
                          std::span<const formalism::ConditionalEffectView<GroundTag>>(evaluator.end_enabled),
                          set,
                          temporal,
                          make,
                          out);
                                 });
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

bool SuccessorGenerator<GroundTag>::applicable(const StateBuilderView<GroundTag>& state, const MonitorProgram<GroundTag>& monitors)
{
    // Nothing to check where the task has neither durative actions nor trajectory constraints.
    if (!m_impl->definition->temporal && monitors.empty())
        return true;
    return over_all_conditions_hold(*m_impl, state) && monitors_viable(StateContext<GroundTag>(*state.context().task(), state), monitors);
}

Z3Solver& SuccessorGenerator<GroundTag>::solver() noexcept { return m_impl->evaluator.solver; }

void SuccessorGenerator<GroundTag>::set_schedule_recorder(ScheduleRecorder* recorder) noexcept { m_impl->evaluator.stepper.set_recorder(recorder); }

void SuccessorGenerator<GroundTag>::set_case(std::span<const std::uint8_t> sides) { m_impl->evaluator.case_sides.assign(sides.begin(), sides.end()); }

std::size_t SuccessorGenerator<GroundTag>::case_decisions() const noexcept { return m_impl->evaluator.cases.decided; }

urd::Store<urd::slots<std::vector<std::vector<std::uint8_t>>>>& SuccessorGenerator<GroundTag>::case_buffers() noexcept { return m_case_buffers; }

SuccessorBuffers& SuccessorGenerator<GroundTag>::buffers() noexcept { return m_impl->evaluator.buffers; }

template<formalism::ActionRowViewConcept Binding>
bool SuccessorGenerator<GroundTag>::generate_successor(const Source& node, Binding binding, const MonitorProgram<GroundTag>& monitors, SuccessorBuilder<DeterministicTag, GroundTag>& out)
{
    const auto in_use = MonitorsInUse<GroundTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    const auto action = m_impl->ground_action_of(binding);
    if (!m_impl->definition->temporal)
    {
        out.accumulators = m_impl->generate(node, action, *out.state, out.delta);
        return m_impl->evaluator.scheduled;
    }
    auto written = DeterministicOutcome<GroundTag> { &out, false };
    action_transition(*m_impl, node, action, writing(m_impl->evaluator.successor_delta), written);
    return written.written;
}

bool SuccessorGenerator<GroundTag>::generate_end_successor(const Source& node, std::uint32_t open, const MonitorProgram<GroundTag>& monitors, SuccessorBuilder<DeterministicTag, GroundTag>& out)
{
    const auto in_use = MonitorsInUse<GroundTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    auto written = DeterministicOutcome<GroundTag> { &out, false };
    end_transition(*this, *m_impl, node, open, writing(m_impl->evaluator.successor_delta), written);
    return written.written;
}

bool SuccessorGenerator<GroundTag>::generate_timed_literal_successor(const Source& node, const MonitorProgram<GroundTag>& monitors, SuccessorBuilder<DeterministicTag, GroundTag>& out)
{
    const auto in_use = MonitorsInUse<GroundTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    m_impl->evaluator.cases.begin(m_impl->evaluator.case_sides);
    auto written = DeterministicOutcome<GroundTag> { &out, false };
    timed_literal_transition(
        m_impl->evaluator,
        node,
        [&](const GroundStateBuilder& state, TimelineBuilder& parts) { return monitor_open_actions(*m_impl, node.context(), state, parts); },
        writing(m_impl->evaluator.successor_delta),
        written);
    return written.written;
}

template<NatureEnvironment E, formalism::ActionRowViewConcept Binding>
void SuccessorGenerator<GroundTag>::generate_successor(const Source& node,
                                                       Binding binding,
                                                       const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<E, GroundTag>, StateRepository<GroundTag>>& out)
{
    const auto in_use = MonitorsInUse<GroundTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    action_transition(*m_impl, node, m_impl->ground_action_of(binding), building(node), out);
}

template<NatureEnvironment E>
void SuccessorGenerator<GroundTag>::generate_end_successor(const Source& node,
                                                           std::uint32_t open,
                                                           const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<E, GroundTag>, StateRepository<GroundTag>>& out)
{
    const auto in_use = MonitorsInUse<GroundTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    end_transition(*this, *m_impl, node, open, building(node), out);
}

template<NatureEnvironment E>
void SuccessorGenerator<GroundTag>::generate_timed_literal_successor(const Source& node, const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<E, GroundTag>, StateRepository<GroundTag>>& out)
{
    const auto in_use = MonitorsInUse<GroundTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    m_impl->evaluator.cases.begin(m_impl->evaluator.case_sides);
    timed_literal_transition(
        m_impl->evaluator,
        node,
        [&](const GroundStateBuilder& state, TimelineBuilder& parts) { return monitor_open_actions(*m_impl, node.context(), state, parts); },
        building(node),
        out);
}

template ActionBindingStatus SuccessorGenerator<GroundTag>::check_action_binding(const Source& node, formalism::ActionRowView binding);
template ActionBindingStatus SuccessorGenerator<GroundTag>::check_action_binding(const Source& node, formalism::ActionRowBuilderView binding);
template bool
SuccessorGenerator<GroundTag>::generate_successor(const Source& node, formalism::ActionRowView binding, const MonitorProgram<GroundTag>& monitors, SuccessorBuilder<DeterministicTag, GroundTag>& out);
template bool SuccessorGenerator<GroundTag>::generate_successor(const Source& node,
                                                                formalism::ActionRowBuilderView binding,
                                                                const MonitorProgram<GroundTag>& monitors, SuccessorBuilder<DeterministicTag, GroundTag>& out);

template void SuccessorGenerator<GroundTag>::generate_successor<NondeterministicTag, formalism::ActionRowView>(
    const Source& node,
    formalism::ActionRowView binding,
    const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<NondeterministicTag, formalism::ActionRowBuilderView>(
    const Source& node,
    formalism::ActionRowBuilderView binding,
    const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_end_successor<NondeterministicTag>(
    const Source& node,
    std::uint32_t open,
    const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_timed_literal_successor<NondeterministicTag>(
    const Source& node,
    const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<ProbabilisticTag, formalism::ActionRowView>(
    const Source& node,
    formalism::ActionRowView binding,
    const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<ProbabilisticTag, formalism::ActionRowBuilderView>(
    const Source& node,
    formalism::ActionRowBuilderView binding,
    const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void
SuccessorGenerator<GroundTag>::generate_end_successor<ProbabilisticTag>(const Source& node,
                                                                        std::uint32_t open,
                                                                        const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_timed_literal_successor<ProbabilisticTag>(
    const Source& node,
    const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<GeneralTag, formalism::ActionRowView>(
    const Source& node,
    formalism::ActionRowView binding,
    const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<GeneralTag, formalism::ActionRowBuilderView>(
    const Source& node,
    formalism::ActionRowBuilderView binding,
    const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);
template void
SuccessorGenerator<GroundTag>::generate_end_successor<GeneralTag>(const Source& node,
                                                                  std::uint32_t open,
                                                                  const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);
template void
SuccessorGenerator<GroundTag>::generate_timed_literal_successor<GeneralTag>(const Source& node,
                                                                            const MonitorProgram<GroundTag>& monitors, urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);

}
