// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_SOLVER_HPP_
#define TYR_DATALOG_SOLVER_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/declarations.hpp"

#include <yggdrasil/execution/declarations.hpp>

namespace tyr::datalog
{

template<TaskKind Kind, AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
void compute_model(ProgramExecutionContext<Kind, AP, TP, CP>& ctx);

template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
void execute_model(ProgramExecutionContext<GroundTag, AP, TP, CP>& ctx, ygg::ExecutionContext& execution_context);

template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
void execute_model(ProgramExecutionContext<LiftedTag, AP, TP, CP>& ctx, ygg::ExecutionContext& execution_context);

}

#endif
