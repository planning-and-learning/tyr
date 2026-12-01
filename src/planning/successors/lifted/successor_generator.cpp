// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"
#include "tyr/formalism/expression_fold.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"

#include "../../nodes/metric.hpp"
#include "../outcome_distributions.hpp"
#include "../temporal_transitions.hpp"
#include "effect_atom_index.hpp"
#include "lifted_outcomes.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/kckp/static_extensions.hpp"
#include "tyr/datalog/solver.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/planning/analysis/variable_domains.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/programs/lifted/action.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/action_executor.hpp"
#include "tyr/planning/successors/applicability_lifted.hpp"
#include "tyr/planning/successors/ground/match_tree/match_tree.hpp"
#include "tyr/planning/monitors/monitor_program.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <algorithm>
#include <cassert>
#include <fmt/ostream.h>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <urd/elements/flat.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::planning
{
namespace
{
using Source = NodeBuilderView<LiftedTag>;
using Builder = urd::builder<State<LiftedTag>, StateRepository<LiftedTag>>;
using Bindings = urd::Store<urd::sequence<formalism::ActionRowView>>;
using BindingData = urd::builder<ygg::Row<formalism::ActionVariant<LiftedTag>>, formalism::Repository>;

/// The action a binding names, read through `repository`: interned (a binding's relation is an interned action schema,
/// as its rows' relation).
void validate_task(const TaskPtr<LiftedTag>& task, const AxiomEvaluator<LiftedTag>& axiom_evaluator)
{
    if (axiom_evaluator.task() != task)
        throw std::invalid_argument("SuccessorGenerator: axiom evaluator belongs to a different task.");
}

void validate_task(const TaskPtr<LiftedTag>& task, const Source& node)
{
    if (node.context().task() != task)
        throw std::invalid_argument("SuccessorGenerator: state belongs to a different task.");
}

}

struct SuccessorGenerator<LiftedTag>::Impl
{
    using Program = ApplicableActionProgram;
    using ActionBindingMap = urd::Store<urd::map<formalism::ActionRowView, formalism::ActionVariantView<GroundTag>>>;
    using StateKey = std::pair<const void*, ygg::uint_t>;

    struct SchemaEvaluator
    {
        formalism::ProgramView<LiftedTag> program;
        const StateInputs* inputs;
        urd::Store<urd::sequence<datalog::Scheduler<LiftedTag>>> schedulers;
    };

    struct Definition
    {
        explicit Definition(TaskPtr<LiftedTag> task);

        TaskPtr<LiftedTag> task;
        Program action_program;
        /// Whether the task is temporal (formalism::is_temporal): its transitions keep a temporal network.
        bool temporal;
        /// The fluent predicates some effect (of an action, an outcome or an end) or timed initial literal adds.
        urd::Store<urd::set<urd::index<formalism::Predicate<formalism::FluentTag>>>> added_predicates;

        /// A numeric constraint of an axiom of a temporal task, and the axiom's arity: a successor with values that depend on
        /// durations not fixed yet decides its instances that read one (lifted_split_axiom_conditions).
        struct AxiomConstraint
        {
            formalism::BooleanOperatorView<LiftedTag> constraint;
            std::size_t arity;
        };

        std::vector<AxiomConstraint> axiom_constraints;
        /// The task's objects and constants: what an axiom constraint's variables range over.
        std::vector<urd::index<formalism::Object>> objects;
    };

    struct Evaluator
    {
        Evaluator(const Definition& definition, ygg::ExecutionContextPtr execution_context);

        ygg::ExecutionContextPtr execution_context;
        /// The builder storage its bindings are drawn from (an enumeration's, a checked binding's).
        formalism::Builder builders;
        ActionBindingMap action_binding_to_ground_action;
        /// The binding the stepper's monitor grounds an open action's conditions in.
        urd::flat_vector<urd::index<formalism::Object>> monitor_binding;
        datalog::ProgramWorkspace<LiftedTag> workspace;
        urd::Store<urd::map<formalism::ActionVariantView<LiftedTag>, SchemaEvaluator>> schema_evaluators;
        /// The scratch of the static extensions of each effect rule (by its index), each kept prepared for its rule's
        /// static consistency graph: rules of different graphs sharing one would rebuild it on every switch.
        std::vector<datalog::StaticExtensionWorkspace> static_extension_workspaces;

        datalog::StaticExtensionWorkspace& static_extension_workspace(std::size_t rule)
        {
            if (rule >= static_extension_workspaces.size())
                static_extension_workspaces.resize(rule + 1);
            return static_extension_workspaces[rule];
        }

        /// The effect atoms of the facts, grouped by action binding.
        EffectAtomIndex effect_atom_index;
        ActionExecutor executor;
        StateDelta successor_delta;
        LiftedOutcomeDistributions outcome_distributions;
        LiftedOutcomeBuilder outcome_builder;
        urd::Store<urd::sequence<LiftedOutcomePick>> outcome_picks;
        Happening happening;
        TemporalStepper stepper;
        bool scheduled = true;
        /// The scope a transition evaluates through where values may depend on durations, the one enumeration, the
        /// monitor and applicable read through, and the solver that checks a new state's constraints over durations.
        SymbolicScope scope;
        SymbolicScope monitor_scope;
        /// The scope a successor's axiom conditions are decided through, and the binding they are grounded in.
        SymbolicScope axiom_scope;
        urd::flat_vector<urd::index<formalism::Object>> axiom_binding;
        Z3Solver solver;
        /// The program the solver decides (a successor's timeline's).
        ScheduleProgram program;
        /// The case of the transition being generated (its scopes split through it), and the one the next takes (its
        /// sides).
        SymbolicCases cases;
        std::vector<std::uint8_t> case_sides;
        /// The monitor program the call being made steps (its caller's: MonitorsInUse); none between calls.
        const MonitorProgram<LiftedTag>* monitors = nullptr;
        /// The buffers it draws while it writes successors.
        SuccessorBuffers buffers;
        /// A start's enabled timed effects and their objects.
        urd::Store<urd::sequence<EnabledEffect>> start_enabled;
        urd::Store<urd::sequence<urd::index<formalism::Object>>> start_enabled_objects;
        /// The objects of the action binding a transition applies.
        urd::Store<urd::sequence<urd::index<formalism::Object>>> transition_objects;
        urd::Store<urd::sequence<urd::index<formalism::Object>>> static_objects;

        /// The facts the workspace holds. A state builder's contents can change, so its facts hold only while enumerating.
        struct Facts
        {
            std::optional<StateKey> state;
            /// The action of the schema program that computed them, or none for the full program (all actions).
            std::optional<urd::index<formalism::ActionVariant<LiftedTag>>> action;
            bool enumerating = false;
        } facts;

        /// The effect atoms of each action in the facts, grouped at the action's first successor.
    };

    /// Computes the facts of the node's state (`state_context`: of the node's state unpacked) with the action's effects
    /// unless the workspace holds them.
    void require_action_facts(const Source& node, formalism::ActionVariantView<LiftedTag> action, const StateContext<LiftedTag>& state_context);

    /// The repository and index of a registered state, or the address of a state builder (`state_context`: of the node's
    /// state unpacked).
    static StateKey state_key(const Source& node, const StateContext<LiftedTag>& state_context)
    {
        if (is_registered(node))
            return { static_cast<const void*>(&node.context()), static_cast<ygg::uint_t>(node.pack().state.value) };
        return { static_cast<const void*>(&state_context.numeric_storage().values()), std::numeric_limits<ygg::uint_t>::max() };
    }

    /// Forgets the facts of a state builder after single-binding work, since the builder can change.
    void end_single_binding_work(const Source& node)
    {
        if (!is_registered(node) && !evaluator.facts.enumerating)
            evaluator.facts.state = std::nullopt;
    }

    Impl(TaskPtr<LiftedTag> task, ygg::ExecutionContextPtr execution_context) :
        definition(std::make_shared<Definition>(std::move(task))),
        evaluator(*definition, std::move(execution_context))
    {
    }

    Impl(std::shared_ptr<const Definition> definition_, ygg::ExecutionContextPtr execution_context) :
        definition(std::move(definition_)),
        evaluator(*this->definition, std::move(execution_context))
    {
    }

    SchemaEvaluator& schema_evaluator(formalism::ActionVariantView<LiftedTag> action)
    {
        const auto it = evaluator.schema_evaluators.find(action);
        // Repository indices can collide across independent factories.
        if (it == evaluator.schema_evaluators.end() || &action.context() != &it->first.context())
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to the task domain.");
        return it->second;
    }

    template<typename Objects>
    bool validate_binding_objects(formalism::ActionVariantView<LiftedTag> action, Objects objects)
    {
        schema_evaluator(action);
        if (objects.size() != action.arity())
            throw std::invalid_argument("SuccessorGenerator: object count does not match action arity.");
        const auto indices = objects.base();
        const auto& target_repository = *definition->task->repository();
        if (!std::ranges::all_of(indices, [&](const auto& value) { return objects.context().contains(value); })
            || !std::ranges::all_of(indices, [&](const auto& value) { return target_repository.contains(value); }))
            return false;
        if (!std::ranges::all_of(objects, [&](const auto& value) { return target_repository.contains(value); }))
            throw std::invalid_argument("SuccessorGenerator: object does not belong to the task repository.");
        return true;
    }

    void validate_binding(formalism::ActionRowBuilderView binding)
    {
        const auto action = action_of(binding);
        if (!binding.context().contains(action.index()))
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to its source repository.");
        if (!validate_binding_objects(action, binding.template resolve<formalism::Object>()))
            throw std::invalid_argument("SuccessorGenerator: object does not belong to the task repository.");
    }

    template<typename Objects>
    ActionBindingStatus check_action_binding(const Source& node, formalism::ActionVariantView<LiftedTag> action, Objects objects);

    /// Computes the facts of the node's state with the action's schema program, or with the full program for all actions.
    void compute_action_facts(const Source& node, std::optional<formalism::ActionVariantView<LiftedTag>> action, const StateContext<LiftedTag>& state_context);

    /// Calls `callback` with each applicable binding (a builder drawn per enumeration) of the action, or of all actions.
    template<typename Callback>
    bool for_each_applicable_action_binding(const Source& node, std::optional<formalism::ActionVariantView<LiftedTag>> action, Callback&& callback);

    template<typename Accept, typename Callback, typename Stop>
    bool
    for_each_applicable_action_binding(const Source& node, std::optional<formalism::ActionVariantView<LiftedTag>> action, Accept accept, Callback callback, Stop stop);

    /// The core: writes the successor of `node` by `binding` (interned, or borrowed) into `out_state`, without axiom closure.
    template<formalism::ActionRowViewConcept Binding>
    Accumulators generate(const Source& node, Binding binding, Builder& out_state, StateDelta& out_delta);

    /// Like generate(), by a ground action.
    Accumulators generate(const Source& node, formalism::ActionVariantView<GroundTag> action, Builder& out_state, StateDelta& out_delta)
    {
        const auto source_state = node.state().unpack();
        const auto state_context = state_context_of(node, source_state);
        return evaluator.executor.apply_action_unregistered(state_context, action, out_state, out_delta);
    }

    template<typename Storage>
    void validate(const Source& node, const Storage& storage, const AxiomEvaluator<LiftedTag>& axiom_evaluator) const
    {
        validate_task(definition->task, node);
        validate_task(definition->task, axiom_evaluator);
        validate_storage(definition->task, node, storage);
    }

    std::shared_ptr<const Definition> definition;
    Evaluator evaluator;
};

namespace
{
/// Adds to `added` the fluent predicates the effects and choices add (nested choices too).
template<typename Effects, typename Choices, typename Added>
void add_added_predicates(Effects effects, Choices choices, Added& added)
{
    for (const auto effect : effects)
        for (const auto literal : effect.effect().literals())
            if (literal.polarity())
                added.insert(literal.atom().predicate().index());
    for (const auto element : choices)
        urd::visit_view(element,
                        [&](auto choice)
                        {
                            for (const auto outcome : choice.outcomes())
                                add_added_predicates(outcome.effects(), outcome.choices(), added);
                        });
}

/// Adds to `added` the fluent predicates the action or durative action `record` (a view of one) adds: its effects, its
/// choices of nature where its environment has them, a durative action's start's, end and timed ones too.
template<typename V, typename Added>
void add_record_added_predicates(V record, Added& added)
{
    using Record = typename urd::view_kind<V>::type;
    const auto action = formalism::instantaneous_of(record);
    const auto no_choices = std::array<formalism::OneOfEffectView<LiftedTag, NondeterministicTag>, 0> {};
    if constexpr (formalism::has_nature_choices<Record>)
        add_added_predicates(action.effects(), action.choices(), added);
    else
        add_added_predicates(action.effects(), no_choices, added);
    if constexpr (formalism::is_durative_action_record<Record>)
    {
        if constexpr (formalism::has_nature_choices<Record>)
            add_added_predicates(record.end_effects(), record.end_choices(), added);
        else
            add_added_predicates(record.end_effects(), no_choices, added);
        add_added_predicates(record.timed_effects(), no_choices, added);
    }
}
}

SuccessorGenerator<LiftedTag>::Impl::Definition::Definition(TaskPtr<LiftedTag> task_) :
    task(std::move(task_)),
    action_program(task->formalism_task()),
    temporal(formalism::is_temporal(task->task())),
    added_predicates()
{
    if (temporal)
    {
        const auto add = [&](const auto axioms)
        {
            for (const auto axiom : axioms)
                for (const auto constraint : axiom.body().numeric_constraints())
                    axiom_constraints.push_back(
                        AxiomConstraint { constraint, urd::visit_view(axiom.body(), [](const auto& body) { return static_cast<std::size_t>(body.arity()); }) });
        };
        add(task->task().domain().axioms());
        add(task->task().axioms());
        if (!axiom_constraints.empty())
        {
            for (const auto constant : task->task().domain().constants())
                objects.push_back(constant.index());
            for (const auto object : task->task().objects())
                objects.push_back(object.index());
        }
    }
    for (const auto action : task->task().domain().actions())
        std::visit([&](auto record) { add_record_added_predicates(record, added_predicates); }, action.variant());
    for (const auto timed_literal : task->task().timed_literals())
        if (timed_literal.literal().polarity())
            added_predicates.insert(timed_literal.literal().atom().predicate().index());
}

SuccessorGenerator<LiftedTag>::Impl::Evaluator::Evaluator(const Definition& definition, ygg::ExecutionContextPtr execution_context_) :
    execution_context(std::move(execution_context_)),
    builders(),
    action_binding_to_ground_action(),
    workspace(definition.action_program.datalog_program()),
    static_extension_workspaces(),
    effect_atom_index(definition.action_program.predicate_to_action_mapping(),
                      definition.action_program.conditional_effect_to_predicate_mapping(),
                      workspace.facts.fact_sets.get<formalism::DerivedTag>(),
                      *workspace.workspace_repository),
    executor()
{
    assert(execution_context);
    for (const auto& [action, schema] : definition.action_program.schema_programs())
        schema_evaluators.emplace(action,
                                  SchemaEvaluator { schema.program,
                                                    &schema.inputs,
                                                    datalog::create_schedulers(schema.strata, schema.listeners, schema.program.context(), schema.program) });
    stepper.set_ordered(has_constraints(*definition.task));
}

void SuccessorGenerator<LiftedTag>::Impl::compute_action_facts(const Source& node,
                                                               std::optional<formalism::ActionVariantView<LiftedTag>> action,
                                                               const StateContext<LiftedTag>& state_context)
{
    auto* schema = action ? &schema_evaluator(*action) : nullptr;
    evaluator.workspace.reset_evaluation();
    evaluator.facts.state = state_key(node, state_context);
    evaluator.facts.action = action ? std::optional(action->index()) : std::nullopt;
    evaluator.effect_atom_index.clear();

    if (schema)
        insert_extended_state(state_context, *definition->task->repository(), *schema->inputs, evaluator.workspace);
    else
        insert_extended_state(state_context, *definition->task->repository(), AllStateInputs {}, evaluator.workspace);

    auto ctx =
        datalog::ProgramExecutionContext<LiftedTag>::from_reset_workspace(evaluator.workspace, schema ? schema->schedulers : evaluator.workspace.schedulers);
    datalog::execute_model(ctx, *evaluator.execution_context);
}

template<typename Callback>
bool SuccessorGenerator<LiftedTag>::Impl::for_each_applicable_action_binding(const Source& node,
                                                                             std::optional<formalism::ActionVariantView<LiftedTag>> action,
                                                                             Callback&& callback)
{
    return for_each_applicable_action_binding(node, action, [](const auto&) { return true; }, std::forward<Callback>(callback), [] { return false; });
}

template<typename Accept, typename Callback, typename Stop>
bool SuccessorGenerator<LiftedTag>::Impl::for_each_applicable_action_binding(const Source& node,
                                                                             std::optional<formalism::ActionVariantView<LiftedTag>> action,
                                                                             Accept accept,
                                                                             Callback callback,
                                                                             Stop stop)
{
    const auto program = action ? schema_evaluator(*action).program : definition->action_program.datalog_program().program();
    if (stop())
        return false;
    if (evaluator.facts.enumerating)
        throw std::logic_error("SuccessorGenerator: applicable action bindings are enumerated already.");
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
    compute_action_facts(node, action, state_context);
    evaluator.facts.enumerating = true;

    struct EndEnumeration
    {
        EndEnumeration(Evaluator::Facts& facts_, bool registered_) : facts(&facts_), registered(registered_) {}

        EndEnumeration(const EndEnumeration&) = delete;
        EndEnumeration& operator=(const EndEnumeration&) = delete;
        EndEnumeration(EndEnumeration&&) = delete;
        EndEnumeration& operator=(EndEnumeration&&) = delete;

        ~EndEnumeration()
        {
            facts->enumerating = false;
            if (!registered)
                facts->state = std::nullopt;
        }

        Evaluator::Facts* facts;
        bool registered;
    } end_enumeration { evaluator.facts, is_registered(node) };

    // The binding the callback receives and its objects, as the grounder binds parameters to them: drawn per enumeration
    // (an enumeration nested in a callback draws its own).
    auto drawn_binding = formalism::checkout<ygg::Row<formalism::ActionVariant<LiftedTag>>>(evaluator.builders);
    auto& scratch_binding = *drawn_binding;
    auto objects = evaluator.buffers.draw<urd::flat_vector<urd::index<formalism::Object>>>();

    auto grounder_context = formalism::GroundingContext { evaluator.workspace.planning_builder, *definition->task->repository(), *objects };
    const auto& mapping = definition->action_program.predicate_to_action_mapping();

    for (const auto rule : program.rules())
    {
        const auto predicate = rule.derived_heads().front().predicate();
        const auto it = mapping.find(predicate);
        if (it == mapping.end())
            continue;  // A conditional effect's rule.
        const auto schema = it->second;
        for (const auto& binding : datalog::rows(evaluator.workspace.facts.fact_sets.get<formalism::DerivedTag>(), predicate.index().value))
        {
            if (stop())
                return false;
            scratch_binding.relation = schema;
            scratch_binding.values.clear();
            objects->clear();
            for (const auto object : binding.template get<urd::index<formalism::Object>>())
            {
                scratch_binding.values.push_back(object.value);
                objects->push_back(object);
            }
            if (!accept(scratch_binding))
                continue;

            assert(is_applicable(formalism::condition_of(schema), ApplicabilityContext { state_context, grounder_context, *definition->task->fdr_context() })
                   && "ApplicableActionProgram emitted an action binding whose condition is not satisfied.");

            // Datalog certifies the action condition, not whether its grounded numeric effects are valid and mutually
            // compatible. Where values may depend on durations, an effect fires in some cases only: the transition checks
            // each case's.
            if (!definition->temporal
                && !evaluator.executor.is_applicable_if_fires(
                    schema,
                    state_context,
                    grounder_context,
                    *definition->task->fdr_context(),
                    [&](auto effect, auto apply) { evaluator.effect_atom_index.for_each_effect_binding(schema, effect, grounder_context.binding(), apply); }))
                continue;
            if (!callback(scratch_binding))
                return false;
        }
    }
    return true;
}

template<formalism::ActionRowViewConcept Binding>
Accumulators SuccessorGenerator<LiftedTag>::Impl::generate(const Source& node, Binding binding, Builder& out_state, StateDelta& out_delta)
{
    evaluator.workspace.binding.clear();
    for (const auto value : binding.values())
        evaluator.workspace.binding.push_back(ygg::decode_value<urd::index<formalism::Object>>(value));

    auto grounder_context = formalism::GroundingContext { evaluator.workspace.planning_builder, *definition->task->repository(), evaluator.workspace.binding };
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    const auto action = action_of(binding);
    if (formalism::is_durative(action))
        throw std::logic_error("SuccessorGenerator: a durative action in a task that is not temporal (it declares neither :durative-actions nor "
                               ":timed-initial-literals).");

    require_action_facts(node, action, state_context);
    const auto accumulators = evaluator.executor.apply_action_unregistered(
        state_context,
        action,
        grounder_context,
        *definition->task->fdr_context(),
        [&](auto effect, auto apply) { evaluator.effect_atom_index.for_each_effect_binding(action, effect, grounder_context.binding(), apply); },
        out_state,
        out_delta);
    end_single_binding_work(node);
    evaluator.scheduled = monitor_successor(
        state_context,
        TransitionKind::APPLY,
        out_state,
        [&](urd::flat_vector<urd::index<formalism::Object>>& objects)
        {
            return borrowed_action(action,
                                   std::span<const urd::index<formalism::Object>>(evaluator.workspace.binding.data(), evaluator.workspace.binding.size()),
                                   objects);
        },
        *evaluator.monitors,
        evaluator.cases,
        evaluator.buffers,
        nullptr);
    return accumulators;
}

void SuccessorGenerator<LiftedTag>::Impl::require_action_facts(const Source& node,
                                                               formalism::ActionVariantView<LiftedTag> action,
                                                               const StateContext<LiftedTag>& state_context)
{
    // The facts of another state, or without the action's effects, come from the action's schema program.
    if (evaluator.facts.state == state_key(node, state_context) && (!evaluator.facts.action || *evaluator.facts.action == action.index()))
        return;
    if (evaluator.facts.enumerating)
        throw std::logic_error("SuccessorGenerator: the state differs from the one whose applicable action bindings are enumerated.");
    compute_action_facts(node, action, state_context);
}

SuccessorGenerator<LiftedTag>::SuccessorGenerator(TaskPtr<LiftedTag> task, ygg::ExecutionContextPtr execution_context) :
    m_impl(std::make_unique<Impl>(std::move(task), std::move(execution_context)))
{
}

SuccessorGenerator<LiftedTag>::SuccessorGenerator(std::unique_ptr<Impl> impl) noexcept : m_impl(std::move(impl)) {}

SuccessorGeneratorPtr<LiftedTag> SuccessorGenerator<LiftedTag>::create(TaskPtr<LiftedTag> task, ygg::ExecutionContextPtr execution_context)
{ return SuccessorGeneratorPtr<LiftedTag>(new SuccessorGenerator<LiftedTag>(std::move(task), std::move(execution_context))); }

SuccessorGenerator<LiftedTag>::~SuccessorGenerator() = default;

SuccessorGeneratorPtr<LiftedTag> SuccessorGenerator<LiftedTag>::make_worker(ygg::ExecutionContextPtr execution_context) const
{ return SuccessorGeneratorPtr<LiftedTag>(new SuccessorGenerator<LiftedTag>(std::make_unique<Impl>(m_impl->definition, std::move(execution_context)))); }

template<typename Objects>
ActionBindingStatus SuccessorGenerator<LiftedTag>::Impl::check_action_binding(const Source& node, formalism::ActionVariantView<LiftedTag> action, Objects objects)
{
    const auto& task = definition->task;
    validate_task(task, node);
    if (!validate_binding_objects(action, objects))
        return ActionBindingStatus::OUTSIDE_PARAMETER_DOMAIN;
    const auto indices = objects.base();

    const auto& domains = task->formalism_task().variable_domains().action_domains.at(action.index()).payload.precondition_domain.payload;
    for (size_t i = 0; i < objects.size(); ++i)
        if (i >= domains.size() || !std::binary_search(domains[i].objects.begin(), domains[i].objects.end(), indices[i]))
            return ActionBindingStatus::OUTSIDE_PARAMETER_DOMAIN;

    // Single-binding work has separate scratch from the tuple held by an outer enumeration callback.
    auto& workspace = evaluator.workspace;
    auto checked = formalism::checkout<ygg::Row<formalism::ActionVariant<LiftedTag>>>(evaluator.builders);
    auto& binding = *checked;
    binding.relation = action;
    auto checked_objects = evaluator.buffers.draw<urd::flat_vector<urd::index<formalism::Object>>>();
    for (const auto object : indices)
    {
        binding.values.push_back(object.value);
        checked_objects->push_back(object);
    }
    auto grounder = formalism::GroundingContext { workspace.planning_builder, *task->repository(), *checked_objects };
    const auto source_state = node.state().unpack();
    const auto state = state_context_of(node, source_state);
    if (!is_applicable(formalism::condition_of(action), ApplicabilityContext { state, grounder, *task->fdr_context() }))
        return ActionBindingStatus::INAPPLICABLE;
    require_action_facts(node, action, state);
    const auto applicable = evaluator.executor.is_applicable_if_fires(
        action,
        state,
        grounder,
        *task->fdr_context(),
        [&](auto effect, auto apply) { evaluator.effect_atom_index.for_each_effect_binding(action, effect, grounder.binding(), apply); });
    end_single_binding_work(node);
    return applicable ? ActionBindingStatus::APPLICABLE : ActionBindingStatus::INAPPLICABLE;
}

template<formalism::ActionRowViewConcept Binding>
ActionBindingStatus SuccessorGenerator<LiftedTag>::check_action_binding(const Source& node, Binding binding)
{
    // A binding builder's row reads its values untyped (ygg::Value): each is an object's index.
    return m_impl->check_action_binding(node, action_of(binding), binding.template resolve<formalism::Object>());
}

void SuccessorGenerator<LiftedTag>::validate_action_binding(ActionBindingView<LiftedTag> binding) { m_impl->validate_binding(binding); }

bool SuccessorGenerator<LiftedTag>::for_each_applicable_action_binding(const Source& node,
                                                                       const ActionBindingFilter<LiftedTag>& filter,
                                                                       const std::function<bool(ActionBindingView<LiftedTag>)>& callback)
{
    validate_task(m_impl->definition->task, node);
    const auto& repository = *m_impl->definition->task->repository();
    return m_impl->for_each_applicable_action_binding(
        node,
        filter.action,
        [&](auto& binding) { return !filter.accept || filter.accept(urd::resolve(binding, repository)); },
        [&](auto& binding) { return callback(urd::resolve(binding, repository)); },
        [&] { return filter.stop && filter.stop(); });
}

formalism::ActionVariantView<GroundTag> SuccessorGenerator<LiftedTag>::ground_action(formalism::ActionRowView binding)
{
    if (const auto it = m_impl->evaluator.action_binding_to_ground_action.find(binding); it != m_impl->evaluator.action_binding_to_ground_action.end())
        return it->second;

    m_impl->evaluator.workspace.binding.clear();
    for (const auto object : binding.get<urd::index<formalism::Object>>())
        m_impl->evaluator.workspace.binding.push_back(object);

    auto grounder_context = formalism::GroundingContext { m_impl->evaluator.workspace.planning_builder,
                                                          *m_impl->definition->task->repository(),
                                                          m_impl->evaluator.workspace.binding };
    // Without a state, an effect has every completed binding that the static consistency graph of its rule allows.
    const auto action = binding.relation();
    const auto objects =
        urd::flat_vector<urd::index<formalism::Object>>(m_impl->evaluator.workspace.binding.begin(), m_impl->evaluator.workspace.binding.end());
    const auto& mapping = m_impl->definition->action_program.conditional_effect_to_predicate_mapping();
    const auto& rules = m_impl->definition->action_program.datalog_program().const_program_workspace().engine.rules;
    const auto schema_rules = m_impl->schema_evaluator(action).program.rules();
    const auto ground_action =
        formalism::ground(
            action,
            grounder_context,
            m_impl->definition->task->formalism_task().variable_domains().action_domains.at(action.index()).payload.preference_domains,
            *m_impl->definition->task->fdr_context(),
            [&](auto effect, auto&& apply)
            {
                const auto it = mapping.find(std::pair(action, effect));
                if (it == mapping.end())
                {
                    apply();
                    return;
                }
                const auto rule =
                    *std::ranges::find_if(schema_rules, [&](auto schema_rule) { return schema_rule.derived_heads().front().predicate() == it->second; });
                datalog::for_each_static_extension(*rules[static_cast<ygg::uint_t>(rule.index().value)],
                                                   std::span<const urd::index<formalism::Object>>(objects.data(), objects.size()),
                                                   m_impl->evaluator.static_extension_workspace(rule.index().value),
                                                   [&](auto extension)
                                                   {
                                                       grounder_context.binding().resize(objects.size());
                                                       grounder_context.binding().insert(grounder_context.binding().end(), extension.begin(), extension.end());
                                                       apply();
                                                   });
                grounder_context.binding().resize(objects.size());
            })
            .first;
    m_impl->evaluator.action_binding_to_ground_action.emplace(binding, ground_action);
    return ground_action;
}

// Lookup
const ApplicableActionProgram& SuccessorGenerator<LiftedTag>::action_program() const noexcept { return m_impl->definition->action_program; }

const TaskPtr<LiftedTag>& SuccessorGenerator<LiftedTag>::task() const noexcept { return m_impl->definition->task; }


// Diagnostics
void SuccessorGenerator<LiftedTag>::print_summary(size_t verbosity) const
{
    if (verbosity < 1)
        return;

    std::cout << "[Successor generator] Summary" << '\n';
    fmt::print(std::cout, "{}\n", m_impl->evaluator.workspace.statistics);
    datalog::print_rule_statistics(m_impl->evaluator.workspace.engine.rules);
}

namespace
{
using LiftedStateBuilder = urd::builder<State<LiftedTag>, StateRepository<LiftedTag>>;
using ActionRow = ygg::Row<formalism::ActionVariant<LiftedTag>>;

/// Puts the objects of an action binding (interned or borrowed) into `objects`.
template<formalism::ActionRowViewConcept Binding>
void set_binding(urd::flat_vector<urd::index<formalism::Object>>& objects, Binding binding)
{
    objects.clear();
    for (const auto value : binding.values())
        objects.push_back(ygg::decode_value<urd::index<formalism::Object>>(value));
}

/// The FDR variables and fluent function terms a lifted condition reads in the grounder's binding (its atoms grounded; a
/// derived literal: every variable).
template<typename Grounder, typename Vars, typename Terms>
void add_lifted_reads(formalism::ConjunctiveConditionView<LiftedTag> condition, Grounder& grounder, formalism::FDRContext& fdr, Vars& variables, Terms& terms)
{
    for (const auto literal : condition.template literals<formalism::FluentTag>())
        variables.push_back(static_cast<std::uint32_t>(fdr.fact(formalism::ground(literal.atom(), grounder).first).variable().index().value));
    if (!condition.template literals<formalism::DerivedTag>().empty())
        variables.push_back(every_variable);
    for (const auto constraint : condition.numeric_constraints())
    {
        add_fluent_terms(formalism::ground(constraint.left_operand(), grounder), terms);
        add_fluent_terms(formalism::ground(constraint.right_operand(), grounder), terms);
    }
}

/// The lifted transitions' shared tools: the grounder over the workspace's binding, the FDR context, and the bindings of
/// an action's effect for which its static condition holds (its static extensions, without the state: a running action's
/// start condition need not hold any more, so the state's effect atoms do not report its end effects).
template<typename Impl>
struct LiftedTools
{
    Impl* impl;
    formalism::GroundingContext<formalism::Builder, formalism::Repository> grounder;
    formalism::FDRContext* fdr;

    explicit LiftedTools(Impl& impl_) :
        impl(&impl_),
        grounder(impl_.evaluator.workspace.planning_builder, *impl_.definition->task->repository(), impl_.evaluator.workspace.binding),
        fdr(impl_.definition->task->fdr_context().get())
    {
    }

    /// Calls `apply` with each static extension of the effect in the grounder's binding (it holds the action binding before
    /// and after); an effect without variables and condition fires once.
    template<typename Apply>
    void for_each_static_binding(formalism::ActionVariantView<LiftedTag> action, formalism::ConditionalEffectView<LiftedTag> effect, const Apply& apply)
    {
        const auto& mapping = impl->definition->action_program.conditional_effect_to_predicate_mapping();
        const auto it = mapping.find(std::pair(action, effect));
        if (it == mapping.end())
        {
            apply();
            return;
        }
        const auto& rules = impl->definition->action_program.datalog_program().const_program_workspace().engine.rules;
        const auto schema_rules = impl->schema_evaluator(action).program.rules();
        const auto rule = *std::ranges::find_if(schema_rules, [&](auto schema_rule) { return schema_rule.derived_heads().front().predicate() == it->second; });
        auto& binding = grounder.binding();
        const auto action_arity = binding.size();
        auto& evaluator = impl->evaluator;
        evaluator.static_objects.clear();
        for (const auto object : binding)
            evaluator.static_objects.push_back(object);
        const auto& rule_workspace = rules[static_cast<ygg::uint_t>(rule.index().value)];
        if (!rule_workspace)
            throw std::logic_error("LiftedTools::for_each_static_binding: the effect's rule has no workspace.");
        datalog::for_each_static_extension(*rule_workspace,
                                           std::span<const urd::index<formalism::Object>>(evaluator.static_objects),
                                           evaluator.static_extension_workspace(rule.index().value),
                                           [&](auto extension)
                                           {
                                               binding.resize(action_arity);
                                               binding.insert(binding.end(), extension.begin(), extension.end());
                                               apply();
                                           });
        binding.resize(action_arity);
    }

    /// The reads of effects (their conditions, for each binding of their variables: evaluated, whether they fire or not).
    template<typename Effects>
    void add_effect_reads(formalism::ActionVariantView<LiftedTag> action, Effects effects, Happening& happening)
    {
        for (const auto effect : effects)
            for_each_static_binding(action, effect, [&] { add_lifted_reads(effect.condition(), grounder, *fdr, happening.reads, happening.numeric_reads); });
    }

    /// The reads of choices: their outcomes' effects' conditions (which include the choices'), nested ones too.
    template<typename Choices>
    void add_choice_reads(formalism::ActionVariantView<LiftedTag> action, Choices choices, Happening& happening)
    {
        for (const auto element : choices)
            urd::visit_view(element,
                            [&](auto choice)
                            {
                                for (const auto outcome : choice.outcomes())
                                {
                                    add_effect_reads(action, outcome.effects(), happening);
                                    add_choice_reads(action, outcome.choices(), happening);
                                }
                            });
    }
};

/// Whether every open durative action's over-all condition holds in `state` (an outcome's; each read lifted, under its
/// binding): what depends on a duration not fixed yet as its happenings committed it; and, where it is new (not found
/// registered) and has constraints over durations the network does not decide, whether some schedule meets them.
template<typename Impl>
bool lifted_over_all_holds(Impl& impl, const StateBuilderView<LiftedTag>& state)
{
    auto& evaluator = impl.evaluator;
    const auto& task = *state.context().task();
    auto context = StateContext<LiftedTag>(task, state);
    const auto& parts = urd::record(context.timeline());
    const auto scoped = impl.definition->temporal;
    if (scoped)
    {
        evaluator.monitor_scope.begin(parts);
        context = context.with_symbolic(evaluator.monitor_scope, Assume {});
    }
    auto grounder = formalism::GroundingContext { evaluator.workspace.planning_builder, *task.repository(), evaluator.workspace.binding };
    const auto applicability_context = ApplicabilityContext { context, grounder, *task.fdr_context() };
    for (const auto& open : parts.open)
    {
        if (scoped)
            evaluator.monitor_scope.set_duration(parts, open.duration, std::nullopt);
        const auto row = urd::resolve(open.action, *task.repository());
        set_binding(grounder.binding(), row);
        if (!with_running_durative_action(row.relation(), [&](auto part) { return is_applicable(part.over_all(), applicability_context); }))
            return false;
    }
    if (scoped && !parts.constraints.empty() && state.pack().index().is_none())
    {
        evaluator.program.assign(parts);
        return evaluator.solver.satisfiable(evaluator.program);
    }
    return true;
}

/// Puts the action binding `row` and the objects of an enabled timed effect into the grounder's binding.
template<typename Grounder, typename Row>
void set_enabled_binding(Grounder& grounder, Row row, const TimelineBuilder& parts, const EnabledEffect& enabled)
{
    set_binding(grounder.binding(), row);
    for (std::uint32_t i = 0; i < enabled.count; ++i)
        grounder.binding().push_back(std::get<urd::index<formalism::Object>>(parts.enabled_objects[enabled.first + i]));
}

/// What the open actions' over-all conditions require of the successor `state` whose temporal part is `parts` (the
/// stepper's monitor): the parts of them over values that depend on durations committed (false where one is decided
/// false); and the timed effects whose over-all part fails in it disabled.
template<typename Impl>
bool lifted_monitor_open_actions(Impl& impl, const StateRepository<LiftedTag>& repository, const LiftedStateBuilder& state, TimelineBuilder& parts)
{
    const auto scoped = impl.definition->temporal;
    if (!scoped && parts.enabled.empty())
        return true;
    auto& evaluator = impl.evaluator;
    const auto& task = *impl.definition->task;
    const auto context = StateContext<LiftedTag>(repository, state);
    auto& scope = evaluator.monitor_scope;
    auto grounder = formalism::GroundingContext { evaluator.workspace.planning_builder, *task.repository(), evaluator.monitor_binding };
    // The over-all conditions' constraints committed; a timed effect's over-all part split on the transition's cases.
    auto splitting = context;
    if (scoped)
    {
        scope.begin(parts);
        const auto committing = context.with_symbolic(scope, Commit {});
        splitting = context.with_symbolic(scope, Split { &evaluator.cases });
        const auto applicability_context = ApplicabilityContext { committing, grounder, *task.fdr_context() };
        for (const auto& open : parts.open)
        {
            scope.set_duration(parts, open.duration, std::nullopt);
            const auto row = urd::resolve(open.action, *task.repository());
            set_binding(grounder.binding(), row);
            if (!with_running_durative_action(row.relation(),
                                              [&](auto part) { return is_applicable(part.over_all().numeric_constraints(), applicability_context); }))
                return false;
        }
    }
    const auto applicability_context = ApplicabilityContext { splitting, grounder, *task.fdr_context() };
    const auto removed = std::ranges::remove_if(parts.enabled,
                                                [&](const EnabledEffect& enabled)
                                                {
                                                    const auto open =
                                                        std::ranges::find_if(parts.open, [&](const OpenAction& each) { return each.start == enabled.start; });
                                                    if (scoped)
                                                        scope.set_duration(parts, open->duration, std::nullopt);
                                                    const auto row = urd::resolve(open->action, *task.repository());
                                                    set_enabled_binding(grounder, row, parts, enabled);
                                                    return !with_running_durative_action(
                                                        row.relation(),
                                                        [&](auto part)
                                                        { return is_applicable(part.timed_effect_over_all_conditions()[enabled.effect.value], applicability_context); });
                                                });
    parts.enabled.erase(removed.begin(), removed.end());
    if (scoped)
        scope.write_into(parts);
    return true;
}

/// Calls `visit(fterm)` with each function term a lifted expression reads (static, fluent and auxiliary alike).
template<typename Visit>
void for_each_lifted_function_term(formalism::FunctionExpressionView<LiftedTag> expression, const Visit& visit)
{
    formalism::for_each_leaf<LiftedTag>(expression,
                                        [&]<typename Leaf>(const Leaf& leaf)
                                        {
                                            if constexpr (std::same_as<Leaf, formalism::FunctionTermView<LiftedTag, formalism::StaticTag>>
                                                          || std::same_as<Leaf, formalism::FunctionTermView<LiftedTag, formalism::FluentTag>>)
                                                visit(leaf);
                                        });
}

/// Decides the instances of the axiom constraints that read a value of the successor `state` depending on a duration
/// not fixed yet as the transition's case says (Split): their sides constraints of the state, so that its
/// derived atoms follow (AxiomEvaluator::extend, at a schedule of the state). An instance binds the constraint's
/// variables so that a fluent function term it reads is such a value (the others' variables range over the task's
/// objects). Nothing where the state has no such value.
// ponytail: an instance's variables the constraint reads but no such value binds range over every object, whatever the
// axiom's other literals require: more cases (each one's constraints consistent), fewer where an instance is filtered by
// the literals first.
template<typename Impl>
void lifted_split_axiom_conditions(Impl& impl, const StateRepository<LiftedTag>& repository, LiftedStateBuilder& state)
{
    auto& parts = state.timeline;
    const auto& definition = *impl.definition;
    if (definition.axiom_constraints.empty() || parts.values.empty())
        return;
    auto& evaluator = impl.evaluator;
    const auto& task = *definition.task;
    auto& scope = evaluator.axiom_scope;
    scope.begin(parts);
    const auto context = StateContext<LiftedTag>(repository, state).with_symbolic(scope, Split { &evaluator.cases });
    auto& binding = evaluator.axiom_binding;
    auto grounder = formalism::GroundingContext { evaluator.workspace.planning_builder, *task.repository(), binding };
    const auto applicability_context = ApplicabilityContext { context, grounder, *task.fdr_context() };
    using Bound = std::vector<std::optional<urd::index<formalism::Object>>>;
    for (const auto& each : definition.axiom_constraints)
    {
        const auto constraint = each.constraint;
        // The constraint's variables (by parameter index).
        auto variables = std::vector<bool>(each.arity, false);
        const auto mark_variables = [&](const auto fterm)
        {
            for (const auto term : fterm.terms())
                visit(
                    [&]<typename Alternative>(Alternative argument)
                    {
                        if constexpr (std::same_as<Alternative, formalism::ParameterPosition>)
                            variables.at(argument.value) = true;
                    },
                    term);
        };
        for_each_lifted_function_term(constraint.left_operand(), mark_variables);
        for_each_lifted_function_term(constraint.right_operand(), mark_variables);
        // Every binding of the variables `bound` leaves unbound, each constraint instance decided.
        const auto decide_all = [&](const auto& self, Bound& bound, std::size_t next) -> void
        {
            while (next < each.arity && (!variables[next] || bound[next].has_value()))
                ++next;
            if (next == each.arity)
            {
                binding.clear();
                for (const auto& object : bound)
                    binding.push_back(object.value_or(definition.objects.front()));
                static_cast<void>(is_applicable(constraint, applicability_context));
                return;
            }
            for (const auto object : definition.objects)
            {
                bound[next] = object;
                self(self, bound, next + 1);
            }
            bound[next].reset();
        };
        for (const auto& value : parts.values)
        {
            const auto symbolic = urd::resolve(value.fterm, *task.repository());
            const auto row = symbolic.row();
            const auto unify_and_decide = [&](const auto fterm)
            {
                if constexpr (std::same_as<std::remove_cvref_t<decltype(fterm)>, formalism::FunctionTermView<LiftedTag, formalism::FluentTag>>)
                {
                    if (fterm.function().index() != symbolic.function().index())
                        return;
                    auto bound = Bound(each.arity);
                    auto position = std::size_t { 0 };
                    auto unifies = true;
                    const auto values = row.values();
                    for (const auto term : fterm.terms())
                    {
                        const auto object = ygg::decode_value<urd::index<formalism::Object>>(values[position++]);
                        visit(
                            [&]<typename Alternative>(Alternative argument)
                            {
                                if constexpr (std::same_as<Alternative, formalism::ParameterPosition>)
                                {
                                    if (bound[argument.value].has_value() && *bound[argument.value] != object)
                                        unifies = false;
                                    bound[argument.value] = object;
                                }
                                else
                                {
                                    if (argument.index() != object)
                                        unifies = false;
                                }
                            },
                            term);
                    }
                    if (unifies)
                        decide_all(decide_all, bound, 0);
                }
            };
            for_each_lifted_function_term(constraint.left_operand(), unify_and_decide);
            for_each_lifted_function_term(constraint.right_operand(), unify_and_decide);
        }
    }
    scope.write_into(parts);
}

/// Writes into `out` the successor of `node` by the happening labeled `label`: each joint outcome of `set` applies
/// `effects` (each in its action binding) and its picks, then adds the happening to the temporal parts (`happening`'s
/// reads given, its writes the effects fired), its outcome filled by `make(apply, outcome, valid)`; failed where the
/// temporal network becomes inconsistent or an open over-all condition does not hold. Effect bindings are those
/// `for_each_effect_binding` reports. The total-time it accumulates is the makespan; values that depend on durations not
/// fixed yet, and the constraints the happening commits, go into its temporal part (through the state context's
/// symbolic scope, where it has one).
template<typename Impl, typename ForEachEffectBinding, typename Make, typename Out>
void lifted_transition(Impl& impl,
                       const NodeBuilderView<LiftedTag>& node,
                       const StateContext<LiftedTag>& state_context,
                       const urd::data<Transition>& label,
                       std::span<const LiftedEffects> effects,
                       OutcomeRange set,
                       ForEachEffectBinding& for_each_effect_binding,
                       const TemporalStepper::Kind& temporal,
                       Make make,
                       Out& out)
{
    auto& evaluator = impl.evaluator;
    auto& fdr = *impl.definition->task->fdr_context();
    auto grounder = formalism::GroundingContext { evaluator.workspace.planning_builder, *impl.definition->task->repository(), evaluator.workspace.binding };
    auto* scope = state_context.symbolic();
    const auto mark = scope != nullptr ? scope->mark() : SymbolicScope::Mark {};
    const auto views = [&](std::span<const LiftedPick> picks)
    {
        evaluator.outcome_picks.clear();
        for (const auto& pick : picks)
            evaluator.outcome_picks.push_back(LiftedOutcomePick { pick.action, pick.effects, evaluator.outcome_builder.binding(pick.binding) });
        return std::span<const LiftedOutcomePick>(evaluator.outcome_picks);
    };
    write_successor(
        out,
        node.context(),
        label,
        evaluator.outcome_distributions,
        set,
        [&](std::span<const LiftedPick> picks)
        { return evaluator.executor.is_applicable_if_fires(effects, views(picks), state_context, grounder, fdr, for_each_effect_binding); },
        [&](std::span<const LiftedPick> picks, auto& outcome)
        {
            const auto picked = views(picks);
            return make(
                [&](LiftedStateBuilder& state)
                {
                    if (scope != nullptr)
                        scope->rewind(mark);
                    auto accumulators = evaluator.executor.apply_effects_unregistered(state_context,
                                                                                      effects,
                                                                                      picked,
                                                                                      grounder,
                                                                                      fdr,
                                                                                      for_each_effect_binding,
                                                                                      state,
                                                                                      evaluator.successor_delta);
                    if (scope != nullptr)
                    {
                        scope->write_into(state.timeline);
                        // A successor's values that its parent had are decided in it already (its constraints).
                        if (scope->wrote())
                            lifted_split_axiom_conditions(impl, node.context(), state);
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
                            [&](urd::flat_vector<urd::index<formalism::Object>>& objects)
                            {
                                if (label.binding.has_value())
                                    return label_action(*impl.definition->task, label, objects);
                                return effects.empty() ? std::optional<formalism::ActionVariantView<LiftedTag>>() :
                                                         borrowed_action(effects.front().action, effects.front().binding, objects);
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
                                                     [&](TimelineBuilder& parts) { return lifted_monitor_open_actions(impl, node.context(), state, parts); }));
                    return accumulators;
                },
                outcome,
                [&evaluator] { return evaluator.scheduled; });
        });
}

/// Whether a durative action started now can end, as the ground task decides it statically (it keeps no durative action
/// whose over-all or end condition no reachable atom satisfies): each static literal of those conditions holds, and
/// each positive fluent one holds now or names a predicate some effect or timed initial literal adds.
// ponytail: a predicate's adders stand in for the ground task's relaxed reachability of each atom; prunes less where that
// reachability is stronger, and reads no derived literal.
template<typename Impl, typename Part, typename Context>
bool can_end(const Impl& impl, Part part, const Context& context)
{
    const auto may_hold = [&](formalism::ConjunctiveConditionView<LiftedTag> condition)
    {
        return std::ranges::all_of(condition.template literals<formalism::StaticTag>(), [&](const auto literal) { return is_applicable(literal, context); })
               && std::ranges::all_of(condition.template literals<formalism::FluentTag>(),
                                      [&](const auto literal)
                                      {
                                          return !literal.polarity() || impl.definition->added_predicates.contains(literal.atom().predicate().index())
                                                 || is_applicable(literal, context);
                                      });
    };
    return may_hold(part.over_all()) && may_hold(part.end_condition());
}

/// The label's binding of a borrowed action binding not interned: a row built in the label, from the pool of `repository`
/// (the repository the label is read through: its values are objects of any of its layers).
template<formalism::ActionRowViewConcept Binding, typename Out>
void build_label_binding(Out& out, const StateRepository<LiftedTag>& repository, Binding binding)
{
    auto& label = urd::built(out.label);
    auto& row = urd::builder_of(label.binding.has_value() ? *label.binding : label.binding.emplace(), repository.builders());
    row.relation = action_of(binding);
    row.values.clear();
    for (const auto value : binding.values())
        row.values.push_back(value);
}

/// A deterministic successor has no label: nothing to keep of a borrowed binding.
template<formalism::ActionRowViewConcept Binding>
void build_label_binding(DeterministicOutcome<LiftedTag>& /*out*/, const StateRepository<LiftedTag>& /*repository*/, Binding /*binding*/)
{
}

/// Writes into `out` the successor of applying the instantaneous action binding, or of starting the durative one (none if
/// its duration is not a nonnegative number), without grounding the action: its effect bindings and its choices'
/// instances are those the state's effect atoms report. Starting interns a borrowed binding, as the state's open actions
/// name it by its key; applying keeps it in the label uninterned.
template<typename Impl, formalism::ActionRowViewConcept Binding, typename Make, typename Out>
void lifted_action_transition(Impl& impl, const NodeBuilderView<LiftedTag>& node, Binding binding, Make make, Out& out)
{
    auto& evaluator = impl.evaluator;
    const auto action = action_of(binding);
    auto tools = LiftedTools<Impl>(impl);
    auto& grounder = tools.grounder;
    set_binding(grounder.binding(), binding);
    const auto source_state = node.state().unpack();
    auto state_context = state_context_of(node, source_state);
    const auto& parent_parts = urd::record(state_context.timeline());
    const auto scoped = impl.definition->temporal;
    auto& scope = evaluator.scope;
    evaluator.cases.begin(evaluator.case_sides);
    // Its program's facts assumed where they read values that depend on durations; its conditions' constraints
    // committed; its effects' conditions (a timed effect's start part too) split on the transition's cases.
    auto assuming = state_context;
    auto committing = state_context;
    auto splitting = state_context;
    if (scoped)
    {
        scope.begin(parent_parts);
        assuming = state_context.with_symbolic(scope, Assume {});
        committing = state_context.with_symbolic(scope, Commit {});
        splitting = state_context.with_symbolic(scope, Split { &evaluator.cases });
        scope.set_duration(parent_parts, DurationPosition(static_cast<DurationPosition::value_type>(parent_parts.durations.size())), std::nullopt);
    }
    impl.require_action_facts(node, action, assuming);

    evaluator.transition_objects.clear();
    for (const auto object : grounder.binding())
        evaluator.transition_objects.push_back(object);
    const auto objects = std::span<const urd::index<formalism::Object>>(evaluator.transition_objects);

    // Where values may depend on durations, an effect's condition the program's facts assumed is decided here (where it
    // reads such a value, as the transition's case says: the scope splits on it).
    auto for_each_effect_binding = [&](formalism::ActionVariantView<LiftedTag> effect_action, formalism::ConditionalEffectView<LiftedTag> effect, auto apply)
    {
        evaluator.effect_atom_index.for_each_effect_binding(
            effect_action,
            effect,
            grounder.binding(),
            [&]
            {
                if (!scoped || is_applicable(effect.condition().numeric_constraints(), ApplicabilityContext { splitting, grounder, *tools.fdr }))
                    apply();
            });
    };
    auto for_each_own_effect_binding = [&](formalism::ConditionalEffectView<LiftedTag> effect, auto apply) { for_each_effect_binding(action, effect, apply); };

    auto& happening = evaluator.happening;
    happening.clear();
    add_lifted_reads(formalism::condition_of(action), grounder, *tools.fdr, happening.reads, happening.numeric_reads);
    tools.add_effect_reads(action, formalism::effects_of(action), happening);
    std::visit(
        [&]<typename V>(V record)
        {
            if constexpr (formalism::has_nature_choices<typename urd::view_kind<V>::type>)
                tools.add_choice_reads(action, formalism::instantaneous_of(record).choices(), happening);
        },
        action.variant());

    auto label = urd::data<Transition>(TransitionKind::APPLY, urd::flat_optional<ActionRowKey>(), 0, std::span<const std::uint8_t>(evaluator.case_sides));
    if constexpr (std::same_as<Binding, formalism::ActionRowView>)
        label.binding = binding.index();
    auto temporal = TemporalStepper::Kind {};
    auto applicable = true;
    std::visit(
        [&]<typename V>(V record)
        {
            if constexpr (formalism::is_durative_action_record<typename urd::view_kind<V>::type>)
            {
                const auto& temporal_part = record;
                if (!label.binding.has_value())
                {
                    auto row = evaluator.builders.template scratch<ActionRow>();
                    urd::store(row->relation, action.index());
                    row->values.clear();
                    for (const auto value : binding.values())
                        urd::append(row->values, value);
                    label.binding = impl.definition->task->repository()->insert(*row).first.index();
                }
                label.kind = TransitionKind::START;
                const auto variable = DurationPosition(static_cast<DurationPosition::value_type>(parent_parts.durations.size()));
                const auto [min_duration, max_duration] = duration_bounds(
                    temporal_part.min_durations(),
                    temporal_part.strict_min_durations(),
                    temporal_part.max_durations(),
                    temporal_part.strict_max_durations(),
                    [&](formalism::FunctionExpressionView<LiftedTag> bound) { return evaluate<SymbolicNodePosition>(formalism::ground(bound, grounder), committing); },
                    committing.symbolic());
                applicable =
                    formalism::Bound::admits(min_duration, max_duration) && can_end(impl, temporal_part, ApplicabilityContext { committing, grounder, *tools.fdr });
                if (scoped)
                    scope.set_duration(parent_parts, variable, formalism::Bound::point(min_duration, max_duration));
                temporal = TemporalStepper::Kind { TransitionKind::START, 0, *label.binding, min_duration, max_duration, 0 };
                add_lifted_reads(temporal_part.over_all(), grounder, *tools.fdr, happening.over_all, happening.numeric_over_all);
                // Its timed effects whose start part holds now are enabled, for each binding of their variables (whether one
                // over a value that depends on a duration holds is the case's).
                evaluator.start_enabled.clear();
                evaluator.start_enabled_objects.clear();
                const auto timed_effects = temporal_part.timed_effects();
                for (std::size_t i = 0; i < timed_effects.size(); ++i)
                    tools.for_each_static_binding(
                        action,
                        timed_effects[i],
                        [&]
                        {
                            const auto context = ApplicabilityContext { splitting, grounder, *tools.fdr };
                            add_lifted_reads(temporal_part.timed_effect_start_conditions()[i], grounder, *tools.fdr, happening.reads, happening.numeric_reads);
                            add_lifted_reads(temporal_part.timed_effect_over_all_conditions()[i],
                                             grounder,
                                             *tools.fdr,
                                             happening.over_all,
                                             happening.numeric_over_all);
                            if (!is_applicable(temporal_part.timed_effect_start_conditions()[i], context))
                                return;
                            const auto& extended = grounder.binding();
                            const auto first = static_cast<std::uint32_t>(evaluator.start_enabled_objects.size());
                            for (auto k = action.arity(); k < extended.size(); ++k)
                                evaluator.start_enabled_objects.push_back(extended[k]);
                            evaluator.start_enabled.push_back(
                                EnabledEffect { Timepoint(0), TimedEffectPosition(static_cast<TimedEffectPosition::value_type>(i)), first, static_cast<std::uint32_t>(evaluator.start_enabled_objects.size()) - first });
                        });
                temporal.enabled = std::span<const EnabledEffect>(evaluator.start_enabled);
                temporal.enabled_objects = std::span<const urd::index<formalism::Object>>(evaluator.start_enabled_objects);
            }
        },
        action.variant());
    if (scoped && applicable)
    {
        // The condition's numeric constraints, the program's facts assumed where they read values that depend on
        // durations.
        applicable = is_applicable(formalism::condition_of(action).numeric_constraints(), ApplicabilityContext { committing, grounder, *tools.fdr });
    }

    if (!applicable)
        start_successor(out, node.context(), label);
    else
    {
        evaluator.outcome_distributions.clear();
        evaluator.outcome_builder.clear();
        const auto set = std::visit(
            [&]<typename V>(V record)
            {
                if constexpr (formalism::has_nature_choices<typename urd::view_kind<V>::type>)
                    return evaluator.outcome_builder.build(
                        evaluator.outcome_distributions, action, formalism::instantaneous_of(record).choices(), grounder.binding(), for_each_own_effect_binding);
                else
                    return evaluator.outcome_distributions.unit();
            },
            action.variant());
        const auto effects = std::array { LiftedEffects { action, formalism::effects_of(action), objects } };
        lifted_transition(impl, node, splitting, label, std::span<const LiftedEffects>(effects), set, for_each_effect_binding, temporal, make, out);
    }
    if (!label.binding.has_value())
        build_label_binding(out, node.context(), binding);
    impl.end_single_binding_work(node);
}

/// Writes into `out` the successor of ending the open durative action at position `open` (none if its end condition does
/// not hold): its end effects and choices apply for the bindings of their variables whose conditions hold, and it reads
/// its over-all condition up to here.
template<typename Impl, typename Make, typename Out>
void lifted_end_transition(Impl& impl, const NodeBuilderView<LiftedTag>& node, std::uint32_t open, Make make, Out& out)
{
    auto& evaluator = impl.evaluator;
    auto tools = LiftedTools<Impl>(impl);
    auto& grounder = tools.grounder;
    const auto source_state = node.state().unpack();
    auto state_context = state_context_of(node, source_state);
    const auto& parent_parts = urd::record(state_context.timeline());
    const auto& open_action = parent_parts.open[open];
    const auto row = urd::resolve(open_action.action, *impl.definition->task->repository());
    const auto action = row.relation();
    const auto label =
        urd::data<Transition>(TransitionKind::END, urd::flat_optional<ActionRowKey>(row.index()), open, std::span<const std::uint8_t>(evaluator.case_sides));
    set_binding(grounder.binding(), row);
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
    const auto committing_context = ApplicabilityContext { committing, grounder, *tools.fdr };
    const auto applicability_context = ApplicabilityContext { splitting, grounder, *tools.fdr };
    with_running_durative_action(action,
                                 [&](auto temporal_part)
                                 {
        const auto [end_min, end_max] = duration_bounds(
            temporal_part.end_min_durations(),
            temporal_part.end_strict_min_durations(),
            temporal_part.end_max_durations(),
            temporal_part.end_strict_max_durations(),
            [&](formalism::FunctionExpressionView<LiftedTag> bound)
            { return evaluate<SymbolicNodePosition>(formalism::ground(bound, committing_context.grounder()), committing); },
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
        if (!is_applicable(temporal_part.end_condition(), committing_context))
        {
            start_successor(out, node.context(), label);
            return;
        }
        evaluator.transition_objects.clear();
        for (const auto object : grounder.binding())
            evaluator.transition_objects.push_back(object);
        const auto objects = std::span<const urd::index<formalism::Object>>(evaluator.transition_objects);

        // An end effect's bindings: its static extensions whose condition holds; a timed effect's: those its start enabled
        // whose end part holds.
        const auto timed_effects = temporal_part.timed_effects();
        auto for_each_effect_binding = [&](formalism::ActionVariantView<LiftedTag> effect_action, formalism::ConditionalEffectView<LiftedTag> effect, auto apply)
        {
            const auto timed = std::ranges::find(timed_effects, effect);
            if (timed != timed_effects.end())
            {
                const auto position = static_cast<std::uint32_t>(timed - timed_effects.begin());
                for (const auto& enabled : parent_parts.enabled)
                    if (enabled.start == open_action.start && enabled.effect.value == position)
                    {
                        set_enabled_binding(grounder, row, parent_parts, enabled);
                        if (is_applicable(effect.condition(), applicability_context))
                            apply();
                    }
                set_binding(grounder.binding(), row);
                return;
            }
            tools.for_each_static_binding(effect_action,
                                          effect,
                                          [&]
                                          {
                                              if (is_applicable(effect.condition(), applicability_context))
                                                  apply();
                                          });
        };
        auto for_each_own_effect_binding = [&](formalism::ConditionalEffectView<LiftedTag> effect, auto apply) { for_each_effect_binding(action, effect, apply); };

        auto& happening = evaluator.happening;
        happening.clear();
        add_lifted_reads(temporal_part.end_condition(), grounder, *tools.fdr, happening.reads, happening.numeric_reads);
        add_lifted_reads(temporal_part.over_all(), grounder, *tools.fdr, happening.reads, happening.numeric_reads);
        tools.add_effect_reads(action, temporal_part.end_effects(), happening);
        if constexpr (formalism::has_nature_choices<typename urd::view_kind<decltype(temporal_part)>::type>)
            tools.add_choice_reads(action, temporal_part.end_choices(), happening);
        for (const auto& enabled : parent_parts.enabled)
            if (enabled.start == open_action.start)
            {
                set_enabled_binding(grounder, row, parent_parts, enabled);
                add_lifted_reads(timed_effects[enabled.effect.value].condition(), grounder, *tools.fdr, happening.reads, happening.numeric_reads);
                add_lifted_reads(temporal_part.timed_effect_over_all_conditions()[enabled.effect.value], grounder, *tools.fdr, happening.reads, happening.numeric_reads);
            }
        set_binding(grounder.binding(), row);

        evaluator.outcome_distributions.clear();
        evaluator.outcome_builder.clear();
        const auto set = [&]
        {
            if constexpr (formalism::has_nature_choices<typename urd::view_kind<decltype(temporal_part)>::type>)
                return evaluator.outcome_builder.build(
                    evaluator.outcome_distributions, action, temporal_part.end_choices(), grounder.binding(), for_each_own_effect_binding);
            else
                return evaluator.outcome_distributions.unit();
        }();
        const auto effects = std::array { LiftedEffects { action, temporal_part.end_effects(), objects }, LiftedEffects { action, timed_effects, objects } };
        auto temporal = TemporalStepper::Kind {};
        temporal.kind = TransitionKind::END;
        temporal.open = open;
        temporal.end_min_duration = end_min;
        temporal.end_max_duration = end_max;
        lifted_transition(impl, node, splitting, label, std::span<const LiftedEffects>(effects), set, for_each_effect_binding, temporal, make, out);
                                 });
}

/// Fills an outcome by writing the applied state into a state builder of `node`'s repository (not closed under the axioms).
inline auto building(const NodeBuilderView<LiftedTag>& node)
{
    return [&node](auto apply, auto& outcome, auto scheduled) { return build_outcome(node, outcome, apply, scheduled); };
}

/// Fills a deterministic successor (its single outcome) by writing the applied state into its state builder.
inline auto writing(StateDelta& delta)
{
    return [&delta](auto apply, auto& out, auto scheduled) { return write_outcome(out, delta, apply, scheduled); };
}
}

bool SuccessorGenerator<LiftedTag>::applicable(const StateBuilderView<LiftedTag>& state, const MonitorProgram<LiftedTag>& monitors)
{
    // Nothing to check where the task has neither durative actions nor trajectory constraints.
    if (!m_impl->definition->temporal && monitors.empty())
        return true;
    return lifted_over_all_holds(*m_impl, state) && monitors_viable(StateContext<LiftedTag>(*state.context().task(), state), monitors);
}

Z3Solver& SuccessorGenerator<LiftedTag>::solver() noexcept { return m_impl->evaluator.solver; }

void SuccessorGenerator<LiftedTag>::set_schedule_recorder(ScheduleRecorder* recorder) noexcept { m_impl->evaluator.stepper.set_recorder(recorder); }

void SuccessorGenerator<LiftedTag>::set_case(std::span<const std::uint8_t> sides) { m_impl->evaluator.case_sides.assign(sides.begin(), sides.end()); }

std::size_t SuccessorGenerator<LiftedTag>::case_decisions() const noexcept { return m_impl->evaluator.cases.decided; }

urd::Store<urd::slots<std::vector<std::vector<std::uint8_t>>>>& SuccessorGenerator<LiftedTag>::case_buffers() noexcept { return m_case_buffers; }

SuccessorBuffers& SuccessorGenerator<LiftedTag>::buffers() noexcept { return m_impl->evaluator.buffers; }

template<formalism::ActionRowViewConcept Binding>
bool SuccessorGenerator<LiftedTag>::generate_successor(const Source& node, Binding binding, const MonitorProgram<LiftedTag>& monitors, SuccessorBuilder<DeterministicTag, LiftedTag>& out)
{
    const auto in_use = MonitorsInUse<LiftedTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    if (!m_impl->definition->temporal)
    {
        out.accumulators = m_impl->generate(node, binding, *out.state, out.delta);
        return m_impl->evaluator.scheduled;
    }
    auto written = DeterministicOutcome<LiftedTag> { &out, false };
    lifted_action_transition(*m_impl, node, binding, writing(m_impl->evaluator.successor_delta), written);
    return written.written;
}

bool SuccessorGenerator<LiftedTag>::generate_end_successor(const Source& node, std::uint32_t open, const MonitorProgram<LiftedTag>& monitors, SuccessorBuilder<DeterministicTag, LiftedTag>& out)
{
    const auto in_use = MonitorsInUse<LiftedTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    auto written = DeterministicOutcome<LiftedTag> { &out, false };
    lifted_end_transition(*m_impl, node, open, writing(m_impl->evaluator.successor_delta), written);
    return written.written;
}

bool SuccessorGenerator<LiftedTag>::generate_timed_literal_successor(const Source& node, const MonitorProgram<LiftedTag>& monitors, SuccessorBuilder<DeterministicTag, LiftedTag>& out)
{
    const auto in_use = MonitorsInUse<LiftedTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    m_impl->evaluator.cases.begin(m_impl->evaluator.case_sides);
    auto written = DeterministicOutcome<LiftedTag> { &out, false };
    timed_literal_transition(
        m_impl->evaluator,
        node,
        [&](const LiftedStateBuilder& state, TimelineBuilder& parts) { return lifted_monitor_open_actions(*m_impl, node.context(), state, parts); },
        writing(m_impl->evaluator.successor_delta),
        written);
    return written.written;
}

template<NatureEnvironment E, formalism::ActionRowViewConcept Binding>
void SuccessorGenerator<LiftedTag>::generate_successor(const Source& node,
                                                       Binding binding,
                                                       const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<E, LiftedTag>, StateRepository<LiftedTag>>& out)
{
    const auto in_use = MonitorsInUse<LiftedTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    lifted_action_transition(*m_impl, node, binding, building(node), out);
}

template<NatureEnvironment E>
void SuccessorGenerator<LiftedTag>::generate_end_successor(const Source& node,
                                                           std::uint32_t open,
                                                           const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<E, LiftedTag>, StateRepository<LiftedTag>>& out)
{
    const auto in_use = MonitorsInUse<LiftedTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    lifted_end_transition(*m_impl, node, open, building(node), out);
}

template<NatureEnvironment E>
void SuccessorGenerator<LiftedTag>::generate_timed_literal_successor(const Source& node, const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<E, LiftedTag>, StateRepository<LiftedTag>>& out)
{
    const auto in_use = MonitorsInUse<LiftedTag>(m_impl->evaluator.monitors, monitors);
    validate_task(m_impl->definition->task, node);
    m_impl->evaluator.cases.begin(m_impl->evaluator.case_sides);
    timed_literal_transition(
        m_impl->evaluator,
        node,
        [&](const LiftedStateBuilder& state, TimelineBuilder& parts) { return lifted_monitor_open_actions(*m_impl, node.context(), state, parts); },
        building(node),
        out);
}

template ActionBindingStatus SuccessorGenerator<LiftedTag>::check_action_binding(const Source& node, formalism::ActionRowView binding);
template ActionBindingStatus SuccessorGenerator<LiftedTag>::check_action_binding(const Source& node, formalism::ActionRowBuilderView binding);
template bool
SuccessorGenerator<LiftedTag>::generate_successor(const Source& node, formalism::ActionRowView binding, const MonitorProgram<LiftedTag>& monitors, SuccessorBuilder<DeterministicTag, LiftedTag>& out);
template bool SuccessorGenerator<LiftedTag>::generate_successor(const Source& node,
                                                                formalism::ActionRowBuilderView binding,
                                                                const MonitorProgram<LiftedTag>& monitors, SuccessorBuilder<DeterministicTag, LiftedTag>& out);

template void SuccessorGenerator<LiftedTag>::generate_successor<NondeterministicTag, formalism::ActionRowView>(
    const Source& node,
    formalism::ActionRowView binding,
    const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<NondeterministicTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void SuccessorGenerator<LiftedTag>::generate_successor<NondeterministicTag, formalism::ActionRowBuilderView>(
    const Source& node,
    formalism::ActionRowBuilderView binding,
    const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<NondeterministicTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void SuccessorGenerator<LiftedTag>::generate_end_successor<NondeterministicTag>(
    const Source& node,
    std::uint32_t open,
    const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<NondeterministicTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void SuccessorGenerator<LiftedTag>::generate_timed_literal_successor<NondeterministicTag>(
    const Source& node,
    const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<NondeterministicTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void SuccessorGenerator<LiftedTag>::generate_successor<ProbabilisticTag, formalism::ActionRowView>(
    const Source& node,
    formalism::ActionRowView binding,
    const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<ProbabilisticTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void SuccessorGenerator<LiftedTag>::generate_successor<ProbabilisticTag, formalism::ActionRowBuilderView>(
    const Source& node,
    formalism::ActionRowBuilderView binding,
    const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<ProbabilisticTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void
SuccessorGenerator<LiftedTag>::generate_end_successor<ProbabilisticTag>(const Source& node,
                                                                        std::uint32_t open,
                                                                        const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<ProbabilisticTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void SuccessorGenerator<LiftedTag>::generate_timed_literal_successor<ProbabilisticTag>(
    const Source& node,
    const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<ProbabilisticTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void SuccessorGenerator<LiftedTag>::generate_successor<GeneralTag, formalism::ActionRowView>(
    const Source& node,
    formalism::ActionRowView binding,
    const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<GeneralTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void SuccessorGenerator<LiftedTag>::generate_successor<GeneralTag, formalism::ActionRowBuilderView>(
    const Source& node,
    formalism::ActionRowBuilderView binding,
    const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<GeneralTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void
SuccessorGenerator<LiftedTag>::generate_end_successor<GeneralTag>(const Source& node,
                                                                  std::uint32_t open,
                                                                  const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<GeneralTag, LiftedTag>, StateRepository<LiftedTag>>& out);
template void
SuccessorGenerator<LiftedTag>::generate_timed_literal_successor<GeneralTag>(const Source& node,
                                                                            const MonitorProgram<LiftedTag>& monitors, urd::builder<Successor<GeneralTag, LiftedTag>, StateRepository<LiftedTag>>& out);

}
