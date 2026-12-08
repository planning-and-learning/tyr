// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/successor_generator.hpp"

#include "../outcome_builder.hpp"
#include "../outcome_distributions.hpp"
#include "../temporal_transitions.hpp"
#include "../transition_workspace.hpp"
#include "../transitions.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/kckp/static_extensions.hpp"
#include "tyr/datalog/lifted/kckp/workspaces/program.hpp"
#include "tyr/datalog/solver.hpp"
#include "tyr/formalism/expression_fold.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/analysis/variable_domains.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/programs/lifted/action.hpp"
#include "tyr/planning/programs/lifted/effect_atom_index.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability_lifted.hpp"
#include "tyr/planning/successors/firing.hpp"
#include "tyr/planning/successors/ground/match_tree/match_tree.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <algorithm>
#include <cassert>
#include <fmt/ostream.h>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <urd/elements/flat_containers.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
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
using Builder = StateBuilder<LiftedTag>;
using Bindings = urd::Store<urd::sequence<formalism::ActionRowView>>;
using BindingData = urd::builder<ygg::Row<formalism::ActionVariant<LiftedTag>>, formalism::Repository>;

void validate_task(const TaskPtr<LiftedTag>& task, const Source& node)
{
    if (node.context().task() != task)
        throw std::invalid_argument("SuccessorGenerator: state belongs to a different task.");
}

}

template<>
struct SuccessorGenerator<LiftedTag>::Impl
{
    using Program = ApplicableActionProgram;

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
    };

    struct Evaluator
    {
        Evaluator(const Definition& definition, ygg::ExecutionContextPtr execution_context);

        ygg::ExecutionContextPtr execution_context;
        /// The builder storage its bindings are drawn from (an enumeration's, a checked binding's).
        formalism::Builder builders;
        /// The binding the stepper's monitor grounds an open action's conditions in.
        urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat> monitor_binding;
        datalog::ProgramWorkspace<LiftedTag> workspace;
        /// The grounders transitions bind effects in (TransitionPolicy::binder): over the workspace's binding, and over the
        /// monitor's.
        formalism::GroundingContext<formalism::Builder, formalism::Repository> grounder;
        formalism::GroundingContext<formalism::Builder, formalism::Repository> monitor_grounder;
        urd::Store<urd::map<formalism::ActionVariantView<LiftedTag>, SchemaEvaluator>> schema_evaluators;

        /// The effect atoms of the facts, grouped by action binding.
        EffectAtomIndex effect_atom_index;
        /// The objects of an action binding a static extension extends.
        urd::Store<urd::sequence<urd::index<formalism::Object>>> static_objects;

        /// What it generates transitions in (transitions.hpp), shared with the ground generator.
        TransitionWorkspace<LiftedTag> transitions;
    };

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
        // A schema from outside (a borrowed binding's): the task's repository holds it before it is read.
        if (!definition->task->repository()->contains(action.index()))
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to the task domain.");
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

    /// A borrowed row from outside the generator validated: its schema the task's, its arity and objects (invalid_argument).
    void validate_binding(formalism::ActionRowBuilderView binding)
    {
        const auto action = action_of(binding);
        if (!binding.context().contains(action.index()))
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to its source repository.");
        if (!validate_binding_objects(action, binding.template resolve<formalism::Object>()))
            throw std::invalid_argument("SuccessorGenerator: object does not belong to the task repository.");
    }

    template<typename Objects>
    std::optional<ActionBindingStatus> admit(formalism::ActionVariantView<LiftedTag> action, Objects objects);

    /// Whether a durative action started now in `binder`'s binding can end, as the ground task decides it statically (it
    /// keeps no durative action whose over-all or end condition no reachable atom satisfies): each static literal of those
    /// conditions holds, and each positive fluent one holds now or names a predicate some effect or timed initial literal
    /// adds.
    template<typename Part>
    bool can_end(Part part, Binder<LiftedTag> binder, const StateContext<LiftedTag>& context) const;

    /// Computes into the workspace the facts of the node's state: with the filter's action's schema program, or with the
    /// full program for all actions (SuccessorGenerator::applicable_actions; they are read through its handle).
    void evaluate(const Source& node, const ActionBindingFilter<LiftedTag>& filter);

    /// Calls `callback` with each applicable binding (a builder drawn per enumeration) of the evaluated facts: of the
    /// action, or of all actions.
    template<typename Accept, typename Callback, typename Stop>
    bool for_each_applicable_action_binding(const Source& node,
                                            std::optional<formalism::ActionVariantView<LiftedTag>> action,
                                            Accept accept,
                                            Callback callback,
                                            Stop stop);

    // The operations SuccessorGenerator forwards to (successor_generator_impl.hpp).

    bool for_each_applicable_action_binding(const Source& node,
                                            const ActionBindingFilter<LiftedTag>& filter,
                                            const std::function<bool(ActionBindingView<LiftedTag>)>& callback);

    /// What a transition of `binding` binds: the binding itself (nothing is grounded); a borrowed row validated first (its
    /// schema the task's, its arity, its objects: invalid_argument otherwise), as ground's names a ground action.
    template<formalism::ActionRowViewConcept Binding>
    Binding transition_binding(Binding binding)
    {
        if constexpr (std::same_as<Binding, formalism::ActionRowBuilderView>)
            validate_binding(binding);
        return binding;
    }

    void print_summary(size_t verbosity) const;
    void absorb_statistics(const Impl& worker);

    std::shared_ptr<const Definition> definition;
    Evaluator evaluator;
};

SuccessorGenerator<LiftedTag>::Impl::Definition::Definition(TaskPtr<LiftedTag> task_) :
    task(std::move(task_)),
    action_program(task->formalism_task()),
    temporal(formalism::is_temporal(task->task())),
    added_predicates()
{
    for (const auto action : task->task().domain().actions())
        formalism::for_each_effect(action,
                                   [&](formalism::ConditionalEffectView<LiftedTag> effect, formalism::OutcomePath /*path*/)
                                   {
                                       for (const auto literal : effect.effect().literals())
                                           if (literal.polarity())
                                               added_predicates.insert(literal.atom().predicate().index());
                                   });
    for (const auto timed_literal : task->task().timed_literals())
        if (timed_literal.literal().polarity())
            added_predicates.insert(timed_literal.literal().atom().predicate().index());
}

SuccessorGenerator<LiftedTag>::Impl::Evaluator::Evaluator(const Definition& definition, ygg::ExecutionContextPtr execution_context_) :
    execution_context(std::move(execution_context_)),
    builders(),
    workspace(definition.action_program.datalog_program()),
    grounder(workspace.planning_builder, *definition.task->repository(), workspace.binding),
    monitor_grounder(workspace.planning_builder, *definition.task->repository(), monitor_binding),
    effect_atom_index(definition.action_program.predicate_to_action_mapping(),
                      definition.action_program.conditional_effect_to_predicate_mapping(),
                      workspace.facts.fact_sets.get<formalism::DerivedTag>(),
                      *workspace.workspace_repository),
    transitions()
{
    assert(execution_context);
    for (const auto& [action, schema] : definition.action_program.schema_programs())
        schema_evaluators.emplace(action,
                                  SchemaEvaluator { schema.program,
                                                    &schema.inputs,
                                                    datalog::create_schedulers(schema.strata, schema.listeners, schema.program.context(), schema.program) });
}

void SuccessorGenerator<LiftedTag>::Impl::evaluate(const Source& node, const ActionBindingFilter<LiftedTag>& filter)
{
    validate_task(definition->task, node);
    auto* schema = filter.action ? &schema_evaluator(*filter.action) : nullptr;
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);
    evaluator.workspace.reset_evaluation();
    evaluator.effect_atom_index.clear();

    if (schema)
        insert_extended_state(state_context, *definition->task->repository(), *schema->inputs, evaluator.workspace);
    else
        insert_extended_state(state_context, *definition->task->repository(), AllStateInputs {}, evaluator.workspace);

    auto ctx =
        datalog::ProgramExecutionContext<LiftedTag>::from_reset_workspace(evaluator.workspace, schema ? schema->schedulers : evaluator.workspace.schedulers);
    datalog::execute_model(ctx, *evaluator.execution_context);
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
    const auto source_state = node.state().unpack();
    const auto state_context = state_context_of(node, source_state);

    // The binding the callback receives and its objects, as the grounder binds parameters to them: drawn per enumeration
    // (an enumeration nested in a callback draws its own).
    auto drawn_binding = formalism::checkout<ygg::Row<formalism::ActionVariant<LiftedTag>>>(evaluator.builders);
    auto& scratch_binding = *drawn_binding;
    auto objects = evaluator.transitions.buffers.draw<urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat>>();

    auto grounder_context = formalism::GroundingContext { evaluator.workspace.planning_builder, *definition->task->repository(), *objects };
    const auto& mapping = definition->action_program.predicate_to_action_mapping();

    for (const auto rule : program.rules())
    {
        const auto predicate = rule.derived_heads().front().predicate();
        const auto it = mapping.find(predicate);
        if (it == mapping.end())
            continue;  // A conditional effect's rule.
        const auto schema = it->second;
        for (const auto& binding : datalog::rows(evaluator.workspace.facts.fact_sets.get<formalism::DerivedTag>(), predicate))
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
                && !collect(
                    schema,
                    state_context,
                    Binder<LiftedTag> { &grounder_context, definition->task->fdr_context().get() },
                    [&](auto effect, auto apply) { evaluator.effect_atom_index.for_each_effect_binding(schema, effect, grounder_context.binding(), apply); },
                    evaluator.transitions.happening.effects,
                    evaluator.transitions.families))
                continue;
            if (!callback(scratch_binding))
                return false;
        }
    }
    return true;
}

template<typename Objects>
std::optional<ActionBindingStatus> SuccessorGenerator<LiftedTag>::Impl::admit(formalism::ActionVariantView<LiftedTag> action, Objects objects)
{
    if (!validate_binding_objects(action, objects))
        return ActionBindingStatus::OUTSIDE_PARAMETER_DOMAIN;
    const auto indices = objects.base();
    const auto& domains = definition->task->formalism_task().variable_domains().action_domains.at(action.index()).payload.precondition_domain.payload;
    for (size_t i = 0; i < objects.size(); ++i)
        if (i >= domains.size() || !std::binary_search(domains[i].objects.begin(), domains[i].objects.end(), indices[i]))
            return ActionBindingStatus::OUTSIDE_PARAMETER_DOMAIN;
    return std::nullopt;
}

// ponytail: a predicate's adders stand in for the ground task's relaxed reachability of each atom; prunes less where that
// reachability is stronger, and reads no derived literal.
template<typename Part>
bool SuccessorGenerator<LiftedTag>::Impl::can_end(Part part, Binder<LiftedTag> binder, const StateContext<LiftedTag>& context) const
{
    const auto bound = context_of(context, binder);
    const auto may_hold = [&](formalism::ConjunctiveConditionView<LiftedTag> condition)
    {
        return std::ranges::all_of(condition.template literals<formalism::StaticTag>(), [&](const auto literal) { return is_applicable(literal, bound); })
               && std::ranges::all_of(condition.template literals<formalism::FluentTag>(),
                                      [&](const auto literal)
                                      {
                                          return !literal.polarity() || definition->added_predicates.contains(literal.atom().predicate().index())
                                                 || is_applicable(literal, bound);
                                      });
    };
    return may_hold(part.over_all()) && may_hold(part.end().condition());
}

bool SuccessorGenerator<LiftedTag>::Impl::for_each_applicable_action_binding(const Source& node,
                                                                             const ActionBindingFilter<LiftedTag>& filter,
                                                                             const std::function<bool(ActionBindingView<LiftedTag>)>& callback)
{
    const auto& repository = *definition->task->repository();
    return for_each_applicable_action_binding(
        node,
        filter.action,
        [&](auto& binding) { return !filter.accept || filter.accept(urd::resolve(binding, repository)); },
        [&](auto& binding) { return callback(urd::resolve(binding, repository)); },
        [&] { return filter.stop && filter.stop(); });
}

void SuccessorGenerator<LiftedTag>::Impl::print_summary(size_t verbosity) const
{
    if (verbosity < 1)
        return;

    std::cout << "[Successor generator] Summary" << '\n';
    fmt::print(std::cout, "{}\n", evaluator.workspace.statistics);
    datalog::print_rule_statistics(evaluator.workspace.engine.rules);
}

void SuccessorGenerator<LiftedTag>::Impl::absorb_statistics(const Impl& worker)
{
    evaluator.workspace.statistics += worker.evaluator.workspace.statistics;
    datalog::absorb_rule_statistics(evaluator.workspace.engine.rules, worker.evaluator.workspace.engine.rules);
}

namespace
{
using LiftedStateBuilder = StateBuilder<LiftedTag>;
using ActionRow = ygg::Row<formalism::ActionVariant<LiftedTag>>;

/// Puts the objects of an action binding (interned or borrowed) into `objects`.
template<formalism::ActionRowViewConcept Binding>
void set_binding(urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat>& objects, Binding binding)
{
    objects.clear();
    for (const auto value : binding.values())
        objects.push_back(ygg::decode_value<urd::index<formalism::Object>>(value));
}

}  // namespace

/// The lifted transitions' policy (transitions.hpp): an action binding is bound in a grounder's binding (Binder<LiftedTag>),
/// without grounding the action. A started or applied action's effect fires in the bindings the state's effect atoms
/// report; an effect's static bindings are its static extensions.
template<typename Impl>
struct TransitionPolicy<LiftedTag, Impl>
{
    /// A transition's: over the workspace's binding.
    static Binder<LiftedTag> binder(Impl& impl) { return Binder<LiftedTag> { &impl.evaluator.grounder, impl.definition->task->fdr_context().get() }; }

    /// The monitor's: over its own binding (it runs inside a transition, whose binding it must keep).
    static Binder<LiftedTag> monitor_binder(Impl& impl)
    { return Binder<LiftedTag> { &impl.evaluator.monitor_grounder, impl.definition->task->fdr_context().get() }; }

    static urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat>& binding(Impl& /*impl*/, Binder<LiftedTag> binder)
    { return binder.grounder->binding(); }

    template<formalism::ActionRowViewConcept Binding>
    static formalism::ActionVariantView<LiftedTag> action_of(Impl& /*impl*/, Binding binding)
    { return ::tyr::planning::action_of(binding); }

    template<formalism::ActionRowViewConcept Binding>
    static void bind(Binder<LiftedTag> binder, Binding binding)
    { set_binding(binder.grounder->binding(), binding); }

    /// Calls `f` with each static extension of the effect in the binder's binding (it holds the action binding before and
    /// after): the bindings of its variables its rule's static consistency graph allows; an effect without variables and
    /// condition once.
    template<typename F>
    static void for_each_static_binding(Impl& impl,
                                        Binder<LiftedTag> binder,
                                        formalism::ActionVariantView<LiftedTag> action,
                                        formalism::ConditionalEffectView<LiftedTag> effect,
                                        F f)
    {
        const auto& mapping = impl.definition->action_program.conditional_effect_to_predicate_mapping();
        const auto it = mapping.find(std::pair(action, effect));
        if (it == mapping.end())
        {
            f();
            return;
        }
        const auto schema_rules = impl.schema_evaluator(action).program.rules();
        const auto rule = *std::ranges::find_if(schema_rules, [&](auto schema_rule) { return schema_rule.derived_heads().front().predicate() == it->second; });
        auto& binding = binder.grounder->binding();
        const auto action_arity = binding.size();
        auto& evaluator = impl.evaluator;
        evaluator.static_objects.clear();
        for (const auto object : binding)
            evaluator.static_objects.push_back(object);
        datalog::for_each_static_extension(evaluator.workspace,
                                           rule,
                                           std::span<const urd::index<formalism::Object>>(evaluator.static_objects),
                                           [&](auto extension)
                                           {
                                               binding.resize(action_arity);
                                               binding.insert(binding.end(), extension.begin(), extension.end());
                                               f();
                                           });
        binding.resize(action_arity);
    }

    /// The bindings the state's effect atoms report.
    template<typename Apply>
    static void for_each_firing_binding(Impl& impl,
                                        Binder<LiftedTag> binder,
                                        formalism::ActionVariantView<LiftedTag> action,
                                        formalism::ConditionalEffectView<LiftedTag> effect,
                                        const StateContext<LiftedTag>& /*state*/,
                                        Apply apply)
    { impl.evaluator.effect_atom_index.for_each_effect_binding(action, effect, binder.grounder->binding(), apply); }

    /// The key of a binding (a start's: the state's open actions name it by its key), a borrowed one interned.
    template<formalism::ActionRowViewConcept Binding>
    static ActionRowKey intern(Impl& impl, Binding binding)
    {
        if constexpr (std::same_as<Binding, formalism::ActionRowView>)
        {
            return binding.index();
        }
        else
        {
            // A data row, from the buffers as the other data rows (the ground generator's lookups).
            auto row = impl.evaluator.transitions.buffers.template draw<urd::data<ActionRow>>();
            row->relation = ::tyr::planning::action_of(binding).index();
            for (const auto value : binding.values())
                row->values.push_back(value);
            return impl.definition->task->repository()->insert(*row).first.index();
        }
    }

    /// A binding's admission (check_action_binding): its objects within its schema's parameter domains. A builder's row
    /// reads its values untyped (ygg::Value): each is an object's index.
    template<formalism::ActionRowViewConcept Binding>
    static std::optional<ActionBindingStatus> admit(Impl& impl, Binding binding)
    { return impl.admit(::tyr::planning::action_of(binding), binding.template resolve<formalism::Object>()); }

    template<typename Part>
    static bool can_end(Impl& impl, Binder<LiftedTag> binder, Part part, const StateContext<LiftedTag>& context)
    { return impl.can_end(part, binder, context); }
};

}  // namespace tyr::planning

#include "../successor_generator_impl.hpp"

namespace tyr::planning
{

template class ApplicableActions<LiftedTag>;
template class SuccessorGenerator<LiftedTag>;

template ActionBindingStatus SuccessorGenerator<LiftedTag>::check_action_binding(const ApplicableActions<LiftedTag>& actions, formalism::ActionRowView binding);
template ActionBindingStatus SuccessorGenerator<LiftedTag>::check_action_binding(const ApplicableActions<LiftedTag>& actions,
                                                                                 formalism::ActionRowBuilderView binding);
template bool SuccessorGenerator<LiftedTag>::generate_successor(const ApplicableActions<LiftedTag>& actions,
                                                                formalism::ActionRowView binding,
                                                                const StateRepository<LiftedTag>& repository,
                                                                SuccessorBuilder<DeterministicTag, LiftedTag>& out);
template bool SuccessorGenerator<LiftedTag>::generate_successor(const ApplicableActions<LiftedTag>& actions,
                                                                formalism::ActionRowBuilderView binding,
                                                                const StateRepository<LiftedTag>& repository,
                                                                SuccessorBuilder<DeterministicTag, LiftedTag>& out);
template bool SuccessorGenerator<LiftedTag>::generate_successor(const ApplicableActions<LiftedTag>& actions,
                                                                formalism::ActionRowView binding,
                                                                const StateRepository<LiftedTag>& repository,
                                                                SuccessorBuilder<DeterministicTag, LiftedTag>& out,
                                                                ScheduleRecorder& recorder);
template bool SuccessorGenerator<LiftedTag>::generate_successor(const ApplicableActions<LiftedTag>& actions,
                                                                formalism::ActionRowBuilderView binding,
                                                                const StateRepository<LiftedTag>& repository,
                                                                SuccessorBuilder<DeterministicTag, LiftedTag>& out,
                                                                ScheduleRecorder& recorder);

template void
SuccessorGenerator<LiftedTag>::generate_successor<NondeterministicTag, formalism::ActionRowView>(const ApplicableActions<LiftedTag>& actions,
                                                                                                 formalism::ActionRowView binding,
                                                                                                 const StateRepository<LiftedTag>& repository,
                                                                                                 SuccessorBuilder<NondeterministicTag, LiftedTag>& out);
template void
SuccessorGenerator<LiftedTag>::generate_successor<NondeterministicTag, formalism::ActionRowBuilderView>(const ApplicableActions<LiftedTag>& actions,
                                                                                                        formalism::ActionRowBuilderView binding,
                                                                                                        const StateRepository<LiftedTag>& repository,
                                                                                                        SuccessorBuilder<NondeterministicTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_end_successor<NondeterministicTag>(const Source& node,
                                                                                         std::uint32_t open,
                                                                                         const StateRepository<LiftedTag>& repository,
                                                                                         SuccessorBuilder<NondeterministicTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_timed_literal_successor<NondeterministicTag>(const Source& node,
                                                                                                   const StateRepository<LiftedTag>& repository,
                                                                                                   SuccessorBuilder<NondeterministicTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_successor<ProbabilisticTag, formalism::ActionRowView>(const ApplicableActions<LiftedTag>& actions,
                                                                                                            formalism::ActionRowView binding,
                                                                                                            const StateRepository<LiftedTag>& repository,
                                                                                                            SuccessorBuilder<ProbabilisticTag, LiftedTag>& out);
template void
SuccessorGenerator<LiftedTag>::generate_successor<ProbabilisticTag, formalism::ActionRowBuilderView>(const ApplicableActions<LiftedTag>& actions,
                                                                                                     formalism::ActionRowBuilderView binding,
                                                                                                     const StateRepository<LiftedTag>& repository,
                                                                                                     SuccessorBuilder<ProbabilisticTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_end_successor<ProbabilisticTag>(const Source& node,
                                                                                      std::uint32_t open,
                                                                                      const StateRepository<LiftedTag>& repository,
                                                                                      SuccessorBuilder<ProbabilisticTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_timed_literal_successor<ProbabilisticTag>(const Source& node,
                                                                                                const StateRepository<LiftedTag>& repository,
                                                                                                SuccessorBuilder<ProbabilisticTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_successor<GeneralTag, formalism::ActionRowView>(const ApplicableActions<LiftedTag>& actions,
                                                                                                      formalism::ActionRowView binding,
                                                                                                      const StateRepository<LiftedTag>& repository,
                                                                                                      SuccessorBuilder<GeneralTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_successor<GeneralTag, formalism::ActionRowBuilderView>(const ApplicableActions<LiftedTag>& actions,
                                                                                                             formalism::ActionRowBuilderView binding,
                                                                                                             const StateRepository<LiftedTag>& repository,
                                                                                                             SuccessorBuilder<GeneralTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_end_successor<GeneralTag>(const Source& node,
                                                                                std::uint32_t open,
                                                                                const StateRepository<LiftedTag>& repository,
                                                                                SuccessorBuilder<GeneralTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_timed_literal_successor<GeneralTag>(const Source& node,
                                                                                          const StateRepository<LiftedTag>& repository,
                                                                                          SuccessorBuilder<GeneralTag, LiftedTag>& out);

template void SuccessorGenerator<LiftedTag>::generate_initial_successor<NondeterministicTag>(const Source& node,
                                                                                             const StateRepository<LiftedTag>& repository,
                                                                                             SuccessorBuilder<NondeterministicTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_initial_successor<ProbabilisticTag>(const Source& node,
                                                                                          const StateRepository<LiftedTag>& repository,
                                                                                          SuccessorBuilder<ProbabilisticTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_initial_successor<GeneralTag>(const Source& node,
                                                                                    const StateRepository<LiftedTag>& repository,
                                                                                    SuccessorBuilder<GeneralTag, LiftedTag>& out);

}
