// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/tasks/lifted/task_grounder.hpp"

#include "grounder.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/datalog/solver.hpp"
#include "tyr/datalog/stepper.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/analysis/variable_domains.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/invariants/mutexes.hpp"
#include "tyr/formalism/planning/invariants/synthesis.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/timed_literal_builder.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/programs/lifted/ground.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/static_state.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <algorithm>
#include <cstdint>
#include <fmt/format.h>
#include <optional>
#include <span>
#include <stdexcept>
#include <unordered_map>
#include <urd/config.hpp>
#include <urd/elements/copy.hpp>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vector>
#include <yggdrasil/formalism/copy.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{

/// Grounds `lifted_task` into `ground_task`, its records into `repository` through `builder`: computes the relaxed
/// reachable model and grounds the actions and axioms of its bindings. Returns the FDR context of the ground task, or none
/// if its goal is unreachable. The model lives only here: it is gone before the caller inserts the ground task.
std::shared_ptr<formalism::FDRContext> ground_task_records(Task<LiftedTag>& lifted_task,
                                                           const GroundTaskInstantiationOptions& options,
                                                           const std::shared_ptr<formalism::Repository>& repository,
                                                           formalism::Builder& builder,
                                                           urd::builder<formalism::Task<GroundTag>, formalism::Repository>& ground_task)
{
    /**
     * Execute datalog program.
     */

    auto ground_program = GroundTaskProgram(lifted_task.formalism_task());
    auto workspace = datalog::ProgramWorkspace<LiftedTag>(ground_program.datalog_program());
    auto ctx = datalog::ProgramExecutionContext(workspace);
    datalog::compute_model(ctx);

    // The reachable fluent atoms, and the derived ones: the task's derived atoms and the program's applicability and
    // effect atoms.
    const auto& fluent_fact_sets = workspace.facts.fact_sets.get<formalism::FluentTag>();
    const auto& derived_fact_sets = workspace.facts.fact_sets.get<formalism::DerivedTag>();
    /**
     * Create basic structures of task
     */

    const auto& planning_task = lifted_task.formalism_task();
    const auto& planning_domain = planning_task.domain();

    auto task = planning_task.task();

    auto grounding_context = formalism::GroundingContext { builder, *repository };

    ground_task.name = task.name();
    ground_task.requirements.clear();
    for (const auto requirement : task.requirements())
        ground_task.requirements.push_back(requirement);
    ground_task.domain = task.domain();
    for (const auto predicate : task.derived_predicates())
        ground_task.derived_predicates.push_back(urd::copy(predicate, *repository, builder));
    for (const auto object : task.objects())
        ground_task.objects.push_back(urd::copy(object, *repository, builder));

    auto initial_atoms = formalism::AtomViewList<GroundTag, formalism::FluentTag> {};
    for (const auto atom : task.atoms<formalism::FluentTag>())
        initial_atoms.push_back(repository->view(urd::copy(atom, *repository, builder)));

    /**
     * Create ground atoms
     */

    auto fluent_atoms = formalism::AtomViewList<GroundTag, formalism::FluentTag> {};
    auto derived_atoms = formalism::AtomViewList<GroundTag, formalism::DerivedTag> {};
    {
        // The program adds no fluent predicates; its derived ones follow the task's (dense indices).
        const auto num_derived_predicates = num_task_derived_predicates(task);
        for (const auto binding : datalog::rows(fluent_fact_sets))
        {
            auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::FluentTag>>(builder);
            atom->row = urd::copy(binding, *repository, builder);
            fluent_atoms.push_back(repository->insert(*atom, builder).first);
        }
        for (const auto binding : datalog::rows(derived_fact_sets))
        {
            if (binding.relation().index().value < num_derived_predicates)
            {
                auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::DerivedTag>>(builder);
                atom->row = urd::copy(binding, *repository, builder);
                derived_atoms.push_back(repository->insert(*atom, builder).first);
            }
        }
    }
    std::sort(fluent_atoms.begin(), fluent_atoms.end());
    std::sort(derived_atoms.begin(), derived_atoms.end());

    auto fluent_atoms_set = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>>(fluent_atoms.begin(), fluent_atoms.end());
    auto derived_atoms_set = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::DerivedTag>>>(derived_atoms.begin(), derived_atoms.end());

    // std::cout << "Fluent atoms:" << std::endl;
    // std::cout << fluent_atoms << std::endl;
    // std::cout << "Derived atoms:" << std::endl;
    // std::cout << derived_atoms << std::endl;

    auto fdr_context = std::shared_ptr<formalism::FDRContext> { nullptr };

    if (options.disable_invariant_synthesis)
    {
        fdr_context = std::make_shared<formalism::FDRContext>(fluent_atoms, repository);
    }
    else
    {
        auto added = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>> {};
        const auto add_literal = [&](const auto& literal)
        {
            if (literal.polarity())
                added.insert(repository->view(urd::copy(literal.atom(), *repository, builder)));
        };
        for (const auto timed_literal : task.timed_literals())
            for (const auto fact : timed_literal.add_facts())
                if (const auto atom = fact.atom())
                    added.insert(repository->view(urd::copy(*atom, *repository, builder)));
        for (const auto outcome : task.initial_outcomes())
            for (const auto literal : outcome.literals())
                add_literal(literal);
        const auto mutex_groups =
            formalism::invariant::choose_mutex_groups(planning_domain, *repository, initial_atoms, fluent_atoms, options.invariant_order, added);
        fdr_context = std::make_shared<formalism::FDRContext>(mutex_groups, repository);
    }

    auto static_atoms = urd::Store<urd::sequence<urd::index<formalism::Atom<GroundTag, formalism::StaticTag>>>, urd::flat>();  // the static state's
    for (const auto atom : task.atoms<formalism::StaticTag>())
    {
        const auto copied = repository->view(urd::copy(atom, *repository, builder));
        urd::append(ground_task.static_atoms, copied);
        static_atoms.push_back(copied.index());
    }
    for (const auto atom : fluent_atoms)
        ground_task.fluent_atoms.push_back(urd::copy(atom, *repository, builder));
    for (const auto atom : derived_atoms)
        ground_task.derived_atoms.push_back(urd::copy(atom, *repository, builder));
    auto static_fterm_values = urd::Store<urd::sequence<urd::index<formalism::FunctionTermValue<GroundTag, formalism::StaticTag>>>, urd::flat>();
    for (const auto fterm_value : task.fterm_values<formalism::StaticTag>())
    {
        const auto copied = repository->view(urd::copy(fterm_value, *repository, builder));
        urd::append(ground_task.static_fterm_values, copied);
        static_fterm_values.push_back(copied.index());
    }
    for (const auto fterm_value : task.fterm_values<formalism::FluentTag>())
        ground_task.fluent_fterm_values.push_back(urd::copy(fterm_value, *repository, builder));
    if (const auto fterm_value = task.total_cost_fterm_value(); fterm_value.has_value())
        ground_task.total_cost_fterm_value = urd::copy(*fterm_value, *repository, builder);
    if (task.metric())
        ground_task.metric = urd::copy(task.metric().value(), *repository, builder);
    for (const auto axiom : task.axioms())
        ground_task.axioms.push_back(urd::copy(axiom, *repository, builder));
    for (const auto outcome : task.initial_outcomes())
        ground_task.initial_outcomes.push_back(urd::copy(outcome, *repository, builder));
    ground_task.goal_reward = task.goal_reward();

    /// --- Create FDR timed literals: an atom no mutex group holds (one only a timed literal deletes) gets its own variable.
    for (const auto timed_literal : task.timed_literals())
    {
        const auto ground_fact = [&](const auto& fact)
        {
            const auto ground = fdr_context->fact(repository->view(urd::copy(fact.atom().value(), *repository, builder)));
            return urd::data<formalism::FDRFact<formalism::FluentTag>>(ground.variable().index(), ground.value());
        };
        auto record = formalism::checkout<formalism::TimedLiteral>(builder);
        record->time = timed_literal.time();
        for (const auto fact : timed_literal.add_facts())
            urd::append(record->add_facts, ground_fact(fact));
        for (const auto fact : timed_literal.del_facts())
            urd::append(record->del_facts, ground_fact(fact));
        urd::append(ground_task.timed_literals, repository->insert(*record, builder));
    }

    /// --- Create FDR variables
    for (const auto variable : fdr_context->variables())
        urd::append(ground_task.fluent_variables, variable);

    /// --- Create FDR fluent facts
    for (const auto atom : task.atoms<formalism::FluentTag>())
        if (const auto fact = std::as_const(*fdr_context).fact(repository->view(urd::copy(atom, *repository, builder))))
            urd::append(ground_task.fluent_facts, urd::data<formalism::FDRFact<formalism::FluentTag>>(fact->variable().index(), fact->value()));

    const auto static_state = StaticState(urd::resolve(static_atoms, *repository), urd::resolve(static_fterm_values, *repository));

    /// --- Create FDR goal
    const auto goal_or_nullopt =
        create_ground_fdr_conjunctive_condition(task.goal(), fluent_atoms_set, derived_atoms_set, static_state, *fdr_context, grounding_context);
    if (goal_or_nullopt.has_value())
        ground_task.goal = *goal_or_nullopt;
    else
        return nullptr;

    /// --- Create FDR actions and axioms

    auto fluent_assign = urd::Store<urd::map<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue>> {};
    auto derived_assign = urd::Store<urd::map<urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>, bool>> {};

    // The relaxed reachable groundings of a mapped conditional effect for an action binding: its rule's bindings that
    // extend it, queried on the model (the rule's body is delete-free, so the model satisfies it where a reachable state
    // does).
    auto stepper = datalog::Stepper(workspace);
    auto action_objects = urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat> {};
    const auto fire = [&](const MappingConditionalEffect& effect, auto&& apply)
    {
        auto& binding = workspace.binding;
        const auto action_arity = binding.size();
        action_objects.clear();
        for (const auto object : binding)
            action_objects.push_back(object);
        stepper.for_each_binding(effect.rule,
                                 action_objects,
                                 [&](auto extension)
                                 {
                                     binding.resize(action_arity);
                                     binding.insert(binding.end(), extension.begin(), extension.end());
                                     apply();
                                 });
        binding.resize(action_arity);
    };

    auto grounder_context = formalism::GroundingContext { workspace.planning_builder, *repository, workspace.binding };
    const auto ground_condition = [&](formalism::ConjunctiveConditionView<LiftedTag> condition)
    { return ground_pruned(condition, fluent_atoms_set, derived_atoms_set, static_state, grounder_context, *fdr_context); };
    const auto ground_effect = [&](formalism::ConditionalEffectView<LiftedTag> effect)
    { return ground_pruned(effect, fluent_atoms_set, derived_atoms_set, static_state, grounder_context, *fdr_context); };
    for (const auto& [action, mapped] : ground_program.actions())
        for (const auto binding : datalog::rows(derived_fact_sets, mapped.applicability))
        {
            workspace.binding.clear();
            for (const auto object : binding.template get<urd::index<formalism::Object>>())
                workspace.binding.push_back(object);

            const auto grounded = ground_action(action, mapped, grounder_context, ground_condition, ground_effect, fire);
            if (!grounded.has_value())
                continue;

            const auto ground_action = *grounded;

            assert(is_statically_applicable(ground_action, static_state));

            if (is_consistent(ground_action, fluent_assign, derived_assign))
                ground_task.ground_actions.push_back(ground_action.index());
        }

    /// --- Ground Axioms

    for (const auto& [predicate, axioms] : ground_program.predicate_to_axiom_mapping())
        for (const auto binding : datalog::rows(derived_fact_sets, predicate))
        {
            workspace.binding.clear();
            for (const auto object : binding.template get<urd::index<formalism::Object>>())
                workspace.binding.push_back(object);

            for (const auto axiom : axioms)
            {
                const auto ground_axiom_or_nullopt = ground_pruned(axiom, fluent_atoms_set, derived_atoms_set, static_state, grounder_context, *fdr_context);
                if (!ground_axiom_or_nullopt.has_value())
                    continue;

                const auto& ground_axiom = ground_axiom_or_nullopt.value();

                assert(is_statically_applicable(ground_axiom, static_state));

                if (is_consistent(ground_axiom, fluent_assign, derived_assign))
                    urd::append(ground_task.ground_axioms, ground_axiom);
            }
        }

    return fdr_context;
}
}

GroundTaskInstantiationResult instantiate_ground_task(Task<LiftedTag>& lifted_task,  //
                                                      const GroundTaskInstantiationOptions& options)
{
    const auto& planning_task = lifted_task.formalism_task();
    auto repository = std::make_shared<formalism::Repository>(planning_task.domain().repository().get());
    auto builder = formalism::Builder();
    auto ground_task = formalism::checkout<formalism::Task<GroundTag>>(builder);

    auto fdr_context = ground_task_records(lifted_task, options, repository, builder, *ground_task);
    if (!fdr_context)
        return GroundTaskInstantiationResult { nullptr, GroundTaskInstantiationStatus::PROVEN_UNSOLVABLE };

    return GroundTaskInstantiationResult { std::make_shared<Task<GroundTag>>(formalism::PlanningTask<GroundTag>(repository->insert(*ground_task, builder).first,
                                                                                                                std::move(fdr_context),
                                                                                                                repository,
                                                                                                                planning_task.domain(),
                                                                                                                planning_task.path())),
                                           GroundTaskInstantiationStatus::SUCCESS };
}
}
