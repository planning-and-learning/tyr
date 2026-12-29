// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/lifted/workspaces/program.hpp"

#include "tyr/datalog/lifted/program.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/termination.hpp"

#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::datalog
{
template<AnnotationPolicyConcept<LiftedTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<LiftedTag> CP>
ProgramWorkspace<LiftedTag, AP, TP, CP>::ProgramWorkspace(const Program<LiftedTag>& program, AP annotation_policy_, TP tp_, CP cost_policy_) :
    const_workspace(&program.const_program_workspace()),
    program_repository(&program.program_repository()),
    workspace_repository(std::make_shared<formalism::Repository>(program_repository)),
    facts(program.program(), *workspace_repository),
    annotation_policy(std::move(annotation_policy_)),
    annotations(program.program()),
    delta_annotations(program.program()),
    tp(std::move(tp_)),
    cost_policy(std::move(cost_policy_)),
    engine(const_workspace->engine, program.program(), program.domains(), facts.fact_sets),
    planning_builder(),
    datalog_builder(),
    schedulers(create_schedulers(program.strata(), program.listeners(), *program_repository, program.program())),
    statistics()
{
    if constexpr (AP::records_propositional_achievers)
        this->annotation_policy.initialize(program.program());
}

template<AnnotationPolicyConcept<LiftedTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<LiftedTag> CP>
void ProgramWorkspace<LiftedTag, AP, TP, CP>::reset_evaluation()
{
    engine.clear();
    cost_buckets.clear();
    tp.clear();
    cost_policy.clear();
    annotations.clear();
    delta_annotations.clear();
    annotation_policy.clear_achievers();
    facts.reset();
    workspace_repository->clear_all();
}

template struct ProgramWorkspace<LiftedTag, NoAnnotationPolicy, NoTerminationPolicy>;
template struct ProgramWorkspace<LiftedTag, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy>;
template struct ProgramWorkspace<LiftedTag, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy>;
template struct ProgramWorkspace<LiftedTag, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy>;
template struct ProgramWorkspace<LiftedTag, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy>;
template struct ProgramWorkspace<LiftedTag, MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>, TerminationPolicy>;
template struct ProgramWorkspace<LiftedTag, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<LiftedTag>>;
template struct ProgramWorkspace<LiftedTag, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy, RuleCostOverridePolicy<LiftedTag>>;
template struct ProgramWorkspace<LiftedTag, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<LiftedTag>>;
template struct ProgramWorkspace<LiftedTag, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy, RuleCostOverridePolicy<LiftedTag>>;
template struct ProgramWorkspace<LiftedTag,
                                 MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>,
                                 TerminationPolicy,
                                 RuleCostOverridePolicy<LiftedTag>>;
template struct ProgramWorkspace<LiftedTag,
                                 MinCostAnnotationWithAchieversPolicy<LiftedTag, MaxAggregation>,
                                 NoTerminationPolicy,
                                 RuleCostOverridePolicy<LiftedTag>>;

ConstProgramWorkspace<LiftedTag>::ConstProgramWorkspace(Program<LiftedTag>& program) :
    facts(program.program().predicates(formalism::StaticTag {}),
          program.program().functions(formalism::StaticTag {}),
          program.program().atoms(formalism::StaticTag {}),
          program.program().fterm_values(formalism::StaticTag {}),
          *program.m_program_repository),
    engine(program.program(), *program.m_program_repository, program.m_analysis, facts.fact_sets)
{
}

}
