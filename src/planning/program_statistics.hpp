// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_PROGRAM_STATISTICS_HPP_
#define TYR_SRC_PLANNING_PROGRAM_STATISTICS_HPP_

#include "tyr/datalog/ground/workspaces/program.hpp"
#include "tyr/datalog/lifted/kckp/workspaces/program.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/datalog/statistics/program.hpp"
#include "tyr/declarations.hpp"

#include <fmt/format.h>
#include <optional>
#include <string_view>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// What the evaluations of a datalog program in `workspace` kept: a ground program keeps none.
template<datalog::AnnotationPolicyConcept<GroundTag> AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept<GroundTag> CP>
std::optional<datalog::ProgramSummary> summarize(const datalog::ProgramWorkspace<GroundTag, AP, TP, CP>& /*workspace*/)
{ return std::nullopt; }

/// What `copies`, lifted workspaces of one program, kept, summed.
template<datalog::AnnotationPolicyConcept<LiftedTag> AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept<LiftedTag> CP>
std::optional<datalog::ProgramSummary> summarize(const urd::Sequence<const datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>*>& copies)
{
    auto statistics = datalog::ProgramStatistics {};
    auto rules = urd::Sequence<const datalog::RuleWorkspaces*> {};
    for (const auto* workspace : copies)
    {
        statistics += workspace->statistics;
        rules.push_back(&workspace->engine.rules);
    }
    const auto [rule_statistics, rule_worker_statistics] = datalog::aggregate_rule_statistics(rules);
    return datalog::ProgramSummary { statistics, rule_statistics, rule_worker_statistics };
}

template<datalog::AnnotationPolicyConcept<LiftedTag> AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept<LiftedTag> CP>
std::optional<datalog::ProgramSummary> summarize(const datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace)
{
    auto one = urd::Sequence<const datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>*> {};
    one.push_back(&workspace);
    return summarize(one);
}

/// Writes `summary` under the title of the component that evaluates the program, or that it keeps none.
inline fmt::format_context::iterator format_summary(const std::optional<datalog::ProgramSummary>& summary, std::string_view title, fmt::format_context& ctx)
{ return summary ? fmt::format_to(ctx.out(), "[{}] Summary\n{}", title, *summary) : fmt::format_to(ctx.out(), "[{}] No statistics", title); }

/// Adds the statistics of a worker's workspace to `workspace`'s: a ground program keeps none.
template<datalog::AnnotationPolicyConcept<GroundTag> AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept<GroundTag> CP>
void absorb_statistics(datalog::ProgramWorkspace<GroundTag, AP, TP, CP>& /*workspace*/, const datalog::ProgramWorkspace<GroundTag, AP, TP, CP>& /*worker*/)
{
}

template<datalog::AnnotationPolicyConcept<LiftedTag> AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept<LiftedTag> CP>
void absorb_statistics(datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace, const datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& worker)
{
    workspace.statistics += worker.statistics;
    datalog::absorb_rule_statistics(workspace.engine.rules, worker.engine.rules);
}

}  // namespace tyr::planning

#endif
