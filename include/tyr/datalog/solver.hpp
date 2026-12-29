// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_SOLVER_HPP_
#define TYR_DATALOG_SOLVER_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/declarations.hpp"

namespace tyr::datalog
{

template<TaskKind Kind, AnnotationPolicyConcept<Kind> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<Kind> CP>
void compute_model(ProgramExecutionContext<Kind, AP, TP, CP>& ctx);

}

#endif
