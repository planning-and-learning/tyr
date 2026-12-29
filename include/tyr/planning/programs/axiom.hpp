// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_PROGRAMS_AXIOM_HPP_
#define TYR_PLANNING_PROGRAMS_AXIOM_HPP_

#include "tyr/datalog/ground/program.hpp"
#include "tyr/datalog/lifted/program.hpp"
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
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/programs/row_to_atom.hpp"

#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{

/// The Datalog program of a task's axioms: a rule per axiom, its body the axiom's body, its head the axiom's. Its strata
/// are the axioms' (negation over derived atoms is stratified).
template<TaskKind Kind>
class AxiomEvaluatorProgram
{
public:
    explicit AxiomEvaluatorProgram(const formalism::PlanningTask<Kind>& task);

    datalog::Program<Kind>& datalog_program() noexcept { return m_datalog_program; }

    [[nodiscard]] const datalog::Program<Kind>& datalog_program() const noexcept { return m_datalog_program; }

    [[nodiscard]] const datalog::ConstProgramWorkspace<Kind>& const_program_workspace() const noexcept { return m_datalog_program.const_program_workspace(); }

    [[nodiscard]] const RowToAtom<Kind>& row_to_atom() const noexcept { return m_row_to_atom; }

private:
    datalog::Program<Kind> m_datalog_program;
    RowToAtom<Kind> m_row_to_atom;
};

template<>
AxiomEvaluatorProgram<GroundTag>::AxiomEvaluatorProgram(const formalism::PlanningTask<GroundTag>& task);

template<>
AxiomEvaluatorProgram<LiftedTag>::AxiomEvaluatorProgram(const formalism::PlanningTask<LiftedTag>& task);

}

#endif
