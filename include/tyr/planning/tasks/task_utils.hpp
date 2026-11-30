// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_TASKS_TASK_UTILS_HPP_
#define TYR_PLANNING_TASKS_TASK_UTILS_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/programs/state_inputs.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <concepts>
#include <cstddef>
#include <limits>
#include <optional>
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

/// The ground atom of a row of `repository`'s, where it holds one.
template<formalism::FactKind F>
std::optional<formalism::AtomView<GroundTag, F>> find_ground_atom(formalism::PredicateRowView<F> row, const formalism::Repository& repository)
{
    auto atom = urd::data<formalism::Atom<GroundTag, F>> {};
    atom.row = row.index();
    return repository.find(atom);
}

/// The number of the task's derived predicates: the program's own follow them (dense indices).
std::size_t num_task_derived_predicates(formalism::TaskView<LiftedTag> task);

/// Every number, as the interval of a value a datalog program reads.
inline ygg::ClosedInterval<ygg::float_t> unbounded_interval()
{ return ygg::ClosedInterval<ygg::float_t>(-std::numeric_limits<ygg::float_t>::infinity(), std::numeric_limits<ygg::float_t>::infinity()); }

/// The interval a datalog program reads for the state's `position`-th value that depends on a duration not fixed yet:
/// its value at `witness` (a schedule of the state: symbolic_witness, by position in its values) where given, any value
/// otherwise (a relaxation's).
inline ygg::ClosedInterval<ygg::float_t> symbolic_interval(std::span<const ygg::float_t> witness, std::size_t position)
{
    if (witness.empty())
        return unbounded_interval();
    return ygg::ClosedInterval<ygg::float_t>(witness[position], witness[position]);
}

/// Inserts into caller-prepared fact storage; reset facts first when replacing a state. The state's rows are the ground
/// program's: it is a layer over the ground task's repository. A value that depends on a duration not fixed yet is its
/// value at `witness` where given (symbolic_interval).
/// ProgramExecutionContext populates assignment indices after insertion.
template<datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void insert_unextended_state(const StateContext<GroundTag>& state,
                             const formalism::Repository& repository,
                             datalog::ProgramWorkspace<GroundTag, AP, TP, CP>& workspace,
                             std::span<const ygg::float_t> witness = {})
{
    auto& fact_sets = workspace.facts.fact_sets.template get<formalism::FluentTag>();
    for (const auto atom : state.fact_storage().atoms())
        datalog::insert(fact_sets, urd::resolve(atom, repository).row().index());
    for (const auto& [fterm, value] : state.numeric_storage().fterm_values())
        datalog::insert(fact_sets, urd::resolve(fterm, repository).row().index(), ygg::ClosedInterval<ygg::float_t>(value, value));
    // A value that depends on a duration not fixed yet: its value at the witness, or any a schedule may give it.
    const auto& values = state.temporal_storage().parts().values;
    for (std::size_t i = 0; i < values.size(); ++i)
        datalog::insert(fact_sets,
                        urd::resolve(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>(values[i].fterm), repository).row().index(),
                        symbolic_interval(witness, i));
}

/// Inserts into caller-prepared fact storage; reset facts first when replacing a state. Each state row the program reads
/// is stored in the workspace layer (the state's own layer is a sibling of the program's).
/// ProgramExecutionContext populates lifted assignment indices after insertion.
template<StateInputsConcept R, datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void insert_unextended_state(const StateContext<LiftedTag>& state,
                             const formalism::Repository& repository,
                             const R& inputs,
                             datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace,
                             std::span<const ygg::float_t> witness = {})
{
    auto& fact_sets = workspace.facts.fact_sets.template get<formalism::FluentTag>();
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
    // A value that depends on a duration not fixed yet: its value at the witness, or any a schedule may give it.
    const auto& values = state.temporal_storage().parts().values;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        const auto fterm = urd::resolve(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>(values[i].fterm), repository);
        if (inputs.reads(fterm.function()))
            datalog::insert(fact_sets, urd::copy(fterm.row(), workspace_repository, workspace.datalog_builder), symbolic_interval(witness, i));
    }
}

/// insert_unextended_state, and the derived atoms.
template<StateInputsConcept R, datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void insert_extended_state(const StateContext<LiftedTag>& state,
                           const formalism::Repository& repository,
                           const R& inputs,
                           datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace)
{
    insert_unextended_state(state, repository, inputs, workspace);
    auto& fact_sets = workspace.facts.fact_sets.template get<formalism::DerivedTag>();
    auto& workspace_repository = *workspace.workspace_repository;
    for (const auto atom_index : state.atom_storage().atoms())
    {
        const auto atom = urd::resolve(atom_index, repository);
        if (inputs.reads(atom.predicate()))
            datalog::insert(fact_sets, urd::copy(atom.row(), workspace_repository, workspace.datalog_builder));
    }
}

/// Sets the derived atoms the program derived in the state: each a row of the task's (the program is a layer over the
/// task's repository), its atom.
template<datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void read_derived_atoms_from_fact_set(urd::builder<State<GroundTag>, StateRepository<GroundTag>>& state,
                                      const formalism::Repository& repository,
                                      const datalog::ProgramWorkspace<GroundTag, AP, TP, CP>& workspace)
{
    const auto& fact_sets = workspace.facts.fact_sets.template get<formalism::DerivedTag>();
    for (ygg::uint_t i = 0; i < fact_sets.predicate.size(); ++i)
        for (const auto row : datalog::rows(fact_sets, i))
        {
            const auto atom = find_ground_atom(row, repository);
            if (!atom.has_value())
                throw std::logic_error("read_derived_atoms_from_fact_set: a derived row's atom is in the task's repository.");
            state.set(*atom);
        }
}

/// Sets the derived atoms of the task's derived predicates (the first `num_task_derived_predicates`) the program
/// derived in the state; `derived_bindings` is scratch.
template<datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void read_derived_atoms_from_fact_set(urd::builder<State<LiftedTag>, StateRepository<LiftedTag>>& state,
                                      formalism::Repository& repository,
                                      std::size_t num_task_derived_predicates,
                                      datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace,
                                      urd::Store<urd::sequence<formalism::PredicateRowView<formalism::DerivedTag>>>& derived_bindings)
{
    const auto& fact_sets = workspace.facts.fact_sets.template get<formalism::DerivedTag>();
    derived_bindings.clear();
    for (std::size_t i = 0; i < num_task_derived_predicates && i < fact_sets.predicate.size(); ++i)
        for (const auto binding : datalog::rows(fact_sets, static_cast<ygg::uint_t>(i)))
            derived_bindings.push_back(binding);

    for (const auto binding : derived_bindings)
    {
        auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::DerivedTag>>(workspace.planning_builder);
        urd::store(atom->row, urd::copy(binding, repository, workspace.planning_builder));
        state.set(repository.insert(*atom, workspace.planning_builder).first);
    }
}

}

#endif
