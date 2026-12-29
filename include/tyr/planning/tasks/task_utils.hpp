// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_TASKS_TASK_UTILS_HPP_
#define TYR_PLANNING_TASKS_TASK_UTILS_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/formalism/insert_row.hpp"
#include "tyr/formalism/planning/queries.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/programs/row_to_atom.hpp"
#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/programs/state_inputs.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/timeline_parts.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <concepts>
#include <cstddef>
#include <ranges>
#include <span>
#include <urd/elements/copy.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/copy.hpp>

namespace tyr::planning
{

/// Inserts into caller-prepared fact storage the state's rows the program reads (`inputs`); reset facts first when
/// replacing a state. The state's rows are the ground program's: it is a layer over the ground task's repository.
/// ProgramExecutionContext populates assignment indices after insertion.
template<StateInputsConcept R,
         datalog::AnnotationPolicyConcept<GroundTag> AP,
         datalog::TerminationPolicyConcept TP,
         datalog::RuleCostPolicyConcept<GroundTag> CP>
void insert_unextended_state(const StateContext<GroundTag>& state,
                             const formalism::Repository& repository,
                             const R& inputs,
                             datalog::ProgramWorkspace<GroundTag, AP, TP, CP>& workspace)
{
    auto& fact_sets = workspace.facts.fact_sets.get(formalism::FluentTag {});
    for (const auto atom_index : state.fact_storage().atoms())
    {
        const auto atom = urd::resolve(atom_index, repository);
        if (inputs.reads(atom.predicate()))
            datalog::insert(fact_sets, atom.row());
    }
    for (const auto& [fterm_index, value] : state.numeric_storage().fterm_values())
    {
        const auto fterm = urd::resolve(fterm_index, repository);
        if (inputs.reads(fterm.function()))
            datalog::insert(fact_sets, fterm.row(), ygg::ClosedInterval<ygg::float_t>(value, value));
    }
}

/// Inserts into caller-prepared fact storage; reset facts first when replacing a state. Each state row the program reads
/// is stored in the workspace layer (the state's own layer is a sibling of the program's).
/// ProgramExecutionContext populates lifted assignment indices after insertion.
template<StateInputsConcept R,
         datalog::AnnotationPolicyConcept<LiftedTag> AP,
         datalog::TerminationPolicyConcept TP,
         datalog::RuleCostPolicyConcept<LiftedTag> CP>
void insert_unextended_state(const StateContext<LiftedTag>& state,
                             const formalism::Repository& repository,
                             const R& inputs,
                             datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace)
{
    auto& fact_sets = workspace.facts.fact_sets.get(formalism::FluentTag {});
    auto& workspace_repository = *workspace.workspace_repository;
    for (const auto atom_index : state.fact_storage().atoms())
    {
        const auto atom = urd::resolve(atom_index, repository);
        if (inputs.reads(atom.predicate()))
            datalog::insert(fact_sets, urd::copy(atom.row(), workspace_repository, workspace.datalog_builder));
    }
    for (const auto& [fterm_index, value] : state.numeric_storage().fterm_values())
    {
        const auto fterm = urd::resolve(fterm_index, repository);
        if (inputs.reads(fterm.function()))
            datalog::insert(fact_sets,
                            urd::copy(fterm.row(), workspace_repository, workspace.datalog_builder),
                            ygg::ClosedInterval<ygg::float_t>(value, value));
    }
}

/// insert_unextended_state, and the derived atoms.
template<StateInputsConcept R,
         datalog::AnnotationPolicyConcept<LiftedTag> AP,
         datalog::TerminationPolicyConcept TP,
         datalog::RuleCostPolicyConcept<LiftedTag> CP>
void insert_extended_state(const ExtendedStateContext<LiftedTag>& state,
                           const formalism::Repository& repository,
                           const R& inputs,
                           datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace)
{
    insert_unextended_state(state, repository, inputs, workspace);
    auto& fact_sets = workspace.facts.fact_sets.get(formalism::DerivedTag {});
    auto& workspace_repository = *workspace.workspace_repository;
    for (const auto atom_index : state.atom_storage().atoms())
    {
        const auto atom = urd::resolve(atom_index, repository);
        if (inputs.reads(atom.predicate()))
            datalog::insert(fact_sets, urd::copy(atom.row(), workspace_repository, workspace.datalog_builder));
    }
}

/// Inserts into caller-prepared fact storage, after the state (insert_unextended_state), what a relaxation of a temporal
/// state reaches without starting an action again, as holding already: the running fact of each running action (its
/// running predicate's row its binding names, interned in `repository`: the program's rules fire its end and timed
/// effects) and the adds of the timed initial literals ahead of it (at no wait). Each running action's ended fact becomes
/// a goal of the evaluation (appended to `added_goals`): a plan ends what it starts (RunPredicates). Only a relaxation
/// reads it: none of it holds in the state.
template<TaskKind Kind, datalog::AnnotationPolicyConcept<Kind> AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept<Kind> CP>
void insert_relaxed_future(const StateContext<Kind>& state,
                           const RunPredicatesMapping& run_predicates,
                           formalism::Repository& repository,
                           datalog::ProgramWorkspace<Kind, AP, TP, CP>& workspace,
                           datalog::AddedGoals& added_goals)
{
    auto& fact_sets = workspace.facts.fact_sets.get(formalism::FluentTag {});
    for (const auto open : state.timeline().open())
    {
        const auto action = urd::held_key(open.action());
        const auto& run = run_predicates.at(action.template get<formalism::ActionVariant<LiftedTag>>());
        const auto binding = urd::resolve(action, *state.task().repository());
        datalog::insert(fact_sets, formalism::insert_row(run.running, binding.values(), repository, workspace.datalog_builder));
        added_goals.push_back(formalism::insert_row(run.ended, binding.values(), repository, workspace.datalog_builder).index());
    }
    const auto literals = state.task().task().timed_literals();
    for (auto i = std::size_t { state.timeline().next_timed_literal().value }; i < literals.size(); ++i)
        for (const auto fact : literals[i].add_facts())
            if (const auto atom = fact.atom())
                datalog::insert(fact_sets, urd::copy(atom->row(), repository, workspace.datalog_builder));
}

/// Sets in `atoms` the derived atoms of the task's derived predicates (the first `num_task_derived_predicates`) the
/// program derived: `row_to_atom` maps each row to its atom in the task's `repository`;
/// `derived_bindings` is scratch.
template<TaskKind Kind, datalog::AnnotationPolicyConcept<Kind> AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept<Kind> CP>
void read_derived_atoms_from_fact_set(AtomStorageBuilder<Kind>& atoms,
                                      std::size_t num_task_derived_predicates,
                                      const datalog::ProgramWorkspace<Kind, AP, TP, CP>& workspace,
                                      const RowToAtom<Kind>& row_to_atom,
                                      formalism::Repository& repository,
                                      formalism::Builder& builder,
                                      urd::Sequence<formalism::PredicateRowView<formalism::DerivedTag>>& derived_bindings)
{
    const auto& fact_sets = workspace.facts.fact_sets.get(formalism::DerivedTag {});
    derived_bindings.clear();
    for (const auto predicate : datalog::predicates(fact_sets) | std::views::take(num_task_derived_predicates))
        for (const auto binding : datalog::rows(fact_sets, predicate))
            derived_bindings.push_back(binding);

    for (const auto binding : derived_bindings)
        atoms.set(row_to_atom(binding, repository, builder));
}

}

#endif
