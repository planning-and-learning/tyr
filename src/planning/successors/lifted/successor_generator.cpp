// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/successor_generator.hpp"

#include "../../program_statistics.hpp"
#include "../outcome_builder.hpp"
#include "../outcome_distributions.hpp"
#include "../temporal_transitions.hpp"
#include "../transition_workspace.hpp"
#include "../transitions.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/kckp/workspaces/program.hpp"
#include "tyr/datalog/solver.hpp"
#include "tyr/datalog/stepper.hpp"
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
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/successors/applicability_lifted.hpp"
#include "tyr/planning/successors/firing.hpp"
#include "tyr/planning/successors/ground/match_tree/match_tree.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <algorithm>
#include <cassert>
#include <fmt/ostream.h>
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

namespace tyr::planning
{
namespace
{
using Source = NodeBuilderView<LiftedTag>;
using Builder = UnextendedStateBuilder<LiftedTag>;
using Bindings = urd::Sequence<formalism::ActionRowView>;
using BindingData = urd::builder<ygg::Row<formalism::ActionVariant<LiftedTag>>, formalism::Repository>;
}

/// The facts of a node's state the action program derives (Impl::evaluate): its applicability atoms.
template<>
struct SuccessorGenerator<LiftedTag>::Evaluation
{
    template<typename Definition>
    explicit Evaluation(const Definition& definition) :
        workspace(definition.action_program.datalog_program()),
        schedulers(create_schedulers(definition.action_program.applicability_program())),
        stepper(workspace)
    {
    }

    Evaluation(const Evaluation&) = delete;
    Evaluation& operator=(const Evaluation&) = delete;
    Evaluation(Evaluation&&) = delete;
    Evaluation& operator=(Evaluation&&) = delete;
    ~Evaluation() = default;

    datalog::ProgramWorkspace<LiftedTag> workspace;
    /// The schedulers of the program of all action rules (the effect rules are not evaluated).
    urd::Sequence<datalog::Scheduler<LiftedTag>> schedulers;
    /// Computes the applicable bindings, which only enumerating them reads: none once they are computed.
    std::optional<datalog::ProgramExecutionContext<LiftedTag>> pending;
    /// Queries the effect rules over the facts, per applicable binding.
    datalog::Stepper<LiftedTag> stepper;

private:
    static urd::Sequence<datalog::Scheduler<LiftedTag>> create_schedulers(const ApplicableActionProgram::SchemaProgram& program)
    { return datalog::create_schedulers(program.strata, program.listeners, program.program.context(), program.program); }
};

template<>
struct SuccessorGenerator<LiftedTag>::Impl
{
    using Program = ApplicableActionProgram;

    struct SchemaEvaluator
    {
        formalism::ProgramView<LiftedTag> program;
        const StateInputs* inputs;
        urd::Sequence<datalog::Scheduler<LiftedTag>> schedulers;
    };

    struct Definition
    {
        explicit Definition(TaskPtr<LiftedTag> task);

        TaskPtr<LiftedTag> task;
        Program action_program;
        /// Whether the task is temporal (formalism::is_temporal): its transitions keep a temporal network.
        bool temporal;
        /// What some effect (of an action, an outcome or an end) or timed initial literal adds (can_end).
        AddedFacts<LiftedTag> added;
    };

    struct Evaluator
    {
        explicit Evaluator(const Definition& definition);

        /// The builder storage its bindings are drawn from (an enumeration's, a checked binding's).
        formalism::Builder builders;
        /// The binding a transition binds effects in, and the one the stepper's monitor grounds an open action's
        /// conditions in.
        urd::Sequence<urd::index<formalism::Object>, urd::flat> binding;
        urd::Sequence<urd::index<formalism::Object>, urd::flat> monitor_binding;
        urd::Slots<Evaluation> evaluations;
        /// The evaluation transitions read before any is selected, which the statistics of workers are added to.
        urd::handle<Evaluation> first;
        /// The evaluation transitions read (its effect atoms, its workspace's static extensions): the last selected
        /// (SuccessorGenerator::select).
        Evaluation* current;
        /// The grounders transitions bind effects in (TransitionPolicy::binder): over the transition's binding, and over the
        /// monitor's.
        formalism::GroundingContext<formalism::Builder, formalism::Repository> grounder;
        formalism::GroundingContext<formalism::Builder, formalism::Repository> monitor_grounder;
        urd::Map<formalism::ActionVariantView<LiftedTag>, SchemaEvaluator> schema_evaluators;
        /// The objects of an action binding a static extension extends.
        urd::Sequence<urd::index<formalism::Object>, urd::flat> static_objects;

        /// What it generates transitions in (transitions.hpp), shared with the ground generator.
        TransitionWorkspace<LiftedTag> transitions;
    };

    Impl(TaskPtr<LiftedTag> task) : definition(std::make_shared<Definition>(std::move(task))), evaluator(*definition) {}

    Impl(std::shared_ptr<const Definition> definition_) : definition(std::move(definition_)), evaluator(*this->definition) {}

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
        const auto action = formalism::action_of(binding);
        if (!binding.context().contains(action.index()))
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to its source repository.");
        if (!validate_binding_objects(action, binding.objects()))
            throw std::invalid_argument("SuccessorGenerator: object does not belong to the task repository.");
    }

    template<typename Objects>
    std::optional<ActionBindingStatus> admit(formalism::ActionVariantView<LiftedTag> action, Objects objects);

    /// Calls `f` with each binding of the variables of `effect` the static consistency graph of its rule allows, seeded with
    /// the action binding in the binder's binding (which holds it before and after).
    template<typename F>
    void for_each_static_binding(Evaluation& evaluation, formalism::Binder<LiftedTag> binder, const MappingConditionalEffect& effect, F f)
    {
        auto& binding = binder.grounder->binding();
        const auto action_arity = binding.size();
        evaluator.static_objects.clear();
        for (const auto object : binding)
            evaluator.static_objects.push_back(object);
        evaluation.stepper.for_each_static_binding(effect.rule,
                                                   evaluator.static_objects,
                                                   [&](auto extension)
                                                   {
                                                       binding.resize(action_arity);
                                                       binding.insert(binding.end(), extension.begin(), extension.end());
                                                       f();
                                                   });
        binding.resize(action_arity);
    }

    /// Calls `apply` with each binding of `effect` in which it fires in the evaluated state, in the binder's binding (which
    /// holds the action binding before and after): the bindings of its rule that extend the action binding.
    template<typename Apply>
    void for_each_firing_binding(Evaluation& evaluation, formalism::Binder<LiftedTag> binder, const MappingConditionalEffect& effect, Apply apply)
    {
        auto& binding = binder.grounder->binding();
        const auto action_arity = binding.size();
        evaluator.static_objects.clear();
        for (const auto object : binding)
            evaluator.static_objects.push_back(object);
        evaluation.stepper.for_each_binding(effect.rule,
                                            evaluator.static_objects,
                                            [&](auto extension)
                                            {
                                                binding.resize(action_arity);
                                                binding.insert(binding.end(), extension.begin(), extension.end());
                                                apply();
                                            });
        binding.resize(action_arity);
    }

    /// Computes into `evaluation` the facts of the node's state: with the filter's action's schema program, or with the
    /// full program for all actions (SuccessorGenerator::applicable_actions; they are read through its handle).
    void evaluate(Evaluation& evaluation, const Source& node, const State& state, const ActionBindingFilter<LiftedTag>& filter);

    /// `evaluation` the one transitions read.
    void select(Evaluation& evaluation) { evaluator.current = &evaluation; }

    /// Whether the condition of `binding`'s action holds in `node`'s state.
    bool condition_holds(const Source& node, const State& state, ActionBindingView<LiftedTag> binding);

    /// Calls `callback` with each applicable binding (a builder drawn per enumeration) of the evaluated facts: of the
    /// action, or of all actions.
    template<typename Accept, typename Callback, typename Stop>
    bool for_each_applicable_action_binding(Evaluation& evaluation,
                                            const Source& node,
                                            const State& state,
                                            std::optional<formalism::ActionVariantView<LiftedTag>> action,
                                            Accept accept,
                                            Callback callback,
                                            Stop stop);

    // The operations SuccessorGenerator forwards to (successor_generator_impl.hpp).

    bool for_each_applicable_action_binding(Evaluation& evaluation,
                                            const Source& node,
                                            const State& state,
                                            const ActionBindingFilter<LiftedTag>& filter,
                                            const std::function<bool(ActionBindingView<LiftedTag>)>& callback);

    /// What a transition of `binding` binds: the binding itself (nothing is grounded); a borrowed row validated first (its
    /// schema the task's, its arity, its objects: invalid_argument otherwise), as ground's names a ground action.
    formalism::ActionRowView transition_binding(formalism::ActionRowView binding) { return binding; }

    formalism::ActionRowBuilderView transition_binding(formalism::ActionRowBuilderView binding)
    {
        validate_binding(binding);
        return binding;
    }

    [[nodiscard]] std::optional<datalog::ProgramSummary> statistics() const;
    void absorb_statistics(const Impl& worker);

    [[nodiscard]] const TaskPtr<LiftedTag>& task() const noexcept { return definition->task; }

    std::shared_ptr<const Definition> definition;
    Evaluator evaluator;
};

SuccessorGenerator<LiftedTag>::Impl::Definition::Definition(TaskPtr<LiftedTag> task_) :
    task(std::move(task_)),
    action_program(task->formalism_task()),
    temporal(formalism::is_temporal(task->task())),
    added(added_facts_of(task->task()))
{
}

SuccessorGenerator<LiftedTag>::Impl::Evaluator::Evaluator(const Definition& definition) :
    builders(),
    evaluations(),
    first(evaluations.make_handle(definition)),
    current(first.get()),
    grounder(builders, *definition.task->repository(), binding),
    monitor_grounder(builders, *definition.task->repository(), monitor_binding),
    transitions()
{
    for (const auto& [action, schema] : definition.action_program.schema_programs())
        schema_evaluators.emplace(action,
                                  SchemaEvaluator { schema.program,
                                                    &schema.inputs,
                                                    datalog::create_schedulers(schema.strata, schema.listeners, schema.program.context(), schema.program) });
}

void SuccessorGenerator<LiftedTag>::Impl::evaluate(Evaluation& evaluation, const Source& node, const State& state, const ActionBindingFilter<LiftedTag>& filter)
{
    validate_task<LiftedTag>(*this, node);
    auto* schema = filter.action ? &schema_evaluator(*filter.action) : nullptr;
    const auto state_context = state_context_of(node, state);
    auto& workspace = evaluation.workspace;
    workspace.reset_evaluation();

    insert_extended_state(state_context,
                          *definition->task->repository(),
                          schema ? *schema->inputs : definition->action_program.applicability_program().inputs,
                          workspace);

    // Creating the context indexes the facts, which the stepper reads for single bindings, too.
    evaluation.pending.emplace(
        datalog::ProgramExecutionContext<LiftedTag>::from_reset_workspace(workspace, schema ? schema->schedulers : evaluation.schedulers));
}

bool SuccessorGenerator<LiftedTag>::Impl::condition_holds(const Source& node, const State& state, ActionBindingView<LiftedTag> binding)
{
    const auto state_context = state_context_of(node, state);
    formalism::bind(evaluator.monitor_grounder, binding.get<urd::index<formalism::Object>>());
    return is_applicable(formalism::condition_of(formalism::action_of(binding)),
                         ApplicabilityContext { state_context, evaluator.monitor_grounder, *definition->task->fdr_context() });
}

template<typename Accept, typename Callback, typename Stop>
bool SuccessorGenerator<LiftedTag>::Impl::for_each_applicable_action_binding(Evaluation& evaluation,
                                                                             [[maybe_unused]] const Source& node,
                                                                             [[maybe_unused]] const State& state,
                                                                             std::optional<formalism::ActionVariantView<LiftedTag>> action,
                                                                             Accept accept,
                                                                             Callback callback,
                                                                             Stop stop)
{
    if (stop())
        return false;

    if (evaluation.pending)
    {
        datalog::compute_model(*evaluation.pending);
        evaluation.pending.reset();
    }

    // The binding the callback receives: drawn per enumeration (an enumeration nested in a callback draws its own).
    auto drawn_binding = formalism::checkout<ygg::Row<formalism::ActionVariant<LiftedTag>>>(evaluator.builders);
    auto& scratch_binding = *drawn_binding;
    const auto& actions = definition->action_program.actions();

    // The applicable bindings of each action (only `action`'s with one), in the order of their rules.
    for (const auto& [schema, mapped] : actions)
    {
        if (action && schema != *action)
            continue;
        for (const auto& binding : datalog::rows(evaluation.workspace.facts.fact_sets.get(formalism::DerivedTag {}), mapped.applicability))
        {
            if (stop())
                return false;
            scratch_binding.relation = schema;
            scratch_binding.values.clear();
            for (const auto object : binding.template get<urd::index<formalism::Object>>())
                scratch_binding.values.push_back(object.value);
            if (!accept(scratch_binding))
                continue;

            assert(condition_holds(node, state, urd::resolve(scratch_binding, *definition->task->repository()))
                   && "ApplicableActionProgram emitted an action binding whose condition is not satisfied.");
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

bool SuccessorGenerator<LiftedTag>::Impl::for_each_applicable_action_binding(Evaluation& evaluation,
                                                                             const Source& node,
                                                                             const State& state,
                                                                             const ActionBindingFilter<LiftedTag>& filter,
                                                                             const std::function<bool(ActionBindingView<LiftedTag>)>& callback)
{
    const auto& repository = *definition->task->repository();
    return for_each_applicable_action_binding(
        evaluation,
        node,
        state,
        filter.action,
        [&](auto& binding) { return !filter.accept || filter.accept(urd::resolve(binding, repository)); },
        [&](auto& binding) { return callback(urd::resolve(binding, repository)); },
        [&] { return filter.stop && filter.stop(); });
}

std::optional<datalog::ProgramSummary> SuccessorGenerator<LiftedTag>::Impl::statistics() const
{
    auto workspaces = urd::Sequence<const datalog::ProgramWorkspace<LiftedTag>*> {};
    evaluator.evaluations.for_each_slot([&](const Evaluation& evaluation) { workspaces.push_back(&evaluation.workspace); });
    return summarize(workspaces);
}

// NOLINTNEXTLINE(readability-make-member-function-const): it writes its first workspace's statistics (through a pointer)
void SuccessorGenerator<LiftedTag>::Impl::absorb_statistics(const Impl& worker)
{
    worker.evaluator.evaluations.for_each_slot([&](const Evaluation& evaluation)
                                               { ::tyr::planning::absorb_statistics(evaluator.first->workspace, evaluation.workspace); });
}

/// The lifted transitions' policy (transitions.hpp): an action binding is bound in a grounder's binding (formalism::Binder<LiftedTag>),
/// without grounding the action. A started or applied action's effect fires in the bindings the state's effect atoms
/// report; an effect's static bindings are its static extensions.
template<typename Impl>
struct TransitionPolicy<LiftedTag, Impl>
{
    /// A transition's: over the workspace's binding.
    static formalism::Binder<LiftedTag> binder(Impl& impl)
    { return formalism::Binder<LiftedTag> { &impl.evaluator.grounder, impl.definition->task->fdr_context().get() }; }

    /// The monitor's: over its own binding (it runs inside a transition, whose binding it must keep).
    static formalism::Binder<LiftedTag> monitor_binder(Impl& impl)
    { return formalism::Binder<LiftedTag> { &impl.evaluator.monitor_grounder, impl.definition->task->fdr_context().get() }; }

    template<formalism::ActionRowViewConcept Binding>
    static formalism::ActionVariantView<LiftedTag> action_of(Impl& /*impl*/, Binding binding)
    { return formalism::action_of(binding); }

    template<formalism::ActionRowViewConcept Binding>
    static void bind(formalism::Binder<LiftedTag> binder, Binding binding)
    { formalism::bind(binder, binding.template get<urd::index<formalism::Object>>()); }

    /// The walk's nodes: those of the action program's mapping of `action`.
    template<typename F>
    static decltype(auto) visit_action(Impl& impl, formalism::ActionVariantView<LiftedTag> action, F f)
    { return f(instantaneous_mapping(impl.definition->action_program.actions().at(action))); }

    template<typename Part>
    static const MappingAction& end_node(Impl& impl, formalism::ActionVariantView<LiftedTag> action, Part /*part*/)
    { return durative_mapping(impl.definition->action_program.actions().at(action)).end; }

    template<typename Part>
    static const MappingDurativeAction& durative_node(Impl& impl, formalism::ActionVariantView<LiftedTag> action, Part /*part*/)
    { return durative_mapping(impl.definition->action_program.actions().at(action)); }

    /// Calls `f` with each static extension of the effect in the binder's binding (it holds the action binding before and
    /// after): the bindings of its variables its rule's static consistency graph allows.
    template<typename F>
    static void for_each_static_binding(Impl& impl,
                                        formalism::Binder<LiftedTag> binder,
                                        formalism::ActionVariantView<LiftedTag> /*action*/,
                                        const MappingConditionalEffect& effect,
                                        F f)
    { impl.for_each_static_binding(*impl.evaluator.current, binder, effect, f); }

    /// The bindings of the effect's rule in the evaluated state that extend the action binding.
    template<typename Apply>
    static void for_each_firing_binding(Impl& impl,
                                        formalism::Binder<LiftedTag> binder,
                                        formalism::ActionVariantView<LiftedTag> /*action*/,
                                        const MappingConditionalEffect& effect,
                                        const ExtendedStateContext<LiftedTag>& /*state*/,
                                        Apply apply)
    { impl.for_each_firing_binding(*impl.evaluator.current, binder, effect, apply); }

    /// The key of a binding (a start's: the state's open actions name it by its key), a borrowed one interned.
    template<formalism::ActionRowViewConcept Binding>
    static ActionRowKey intern(Impl& impl, Binding binding)
    { return ::tyr::planning::intern(*impl.definition->task->repository(), binding, impl.evaluator.builders).index(); }

    /// A binding's admission (check_action_binding): its objects within its schema's parameter domains. A builder's row
    /// reads its values untyped (ygg::Value): each is an object's index.
    template<formalism::ActionRowViewConcept Binding>
    static std::optional<ActionBindingStatus> admit(Impl& impl, Binding binding)
    { return impl.admit(formalism::action_of(binding), binding.objects()); }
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
                                                                                         const State& state,
                                                                                         std::uint32_t open,
                                                                                         const StateRepository<LiftedTag>& repository,
                                                                                         SuccessorBuilder<NondeterministicTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_timed_literal_successor<NondeterministicTag>(const Source& node,
                                                                                                   const State& state,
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
                                                                                      const State& state,
                                                                                      std::uint32_t open,
                                                                                      const StateRepository<LiftedTag>& repository,
                                                                                      SuccessorBuilder<ProbabilisticTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_timed_literal_successor<ProbabilisticTag>(const Source& node,
                                                                                                const State& state,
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
                                                                                const State& state,
                                                                                std::uint32_t open,
                                                                                const StateRepository<LiftedTag>& repository,
                                                                                SuccessorBuilder<GeneralTag, LiftedTag>& out);
template void SuccessorGenerator<LiftedTag>::generate_timed_literal_successor<GeneralTag>(const Source& node,
                                                                                          const State& state,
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
