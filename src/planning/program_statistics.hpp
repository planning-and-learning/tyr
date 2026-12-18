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

#include <fmt/ostream.h>
#include <iostream>
#include <string_view>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// Prints the statistics a datalog program workspace kept, under `title`: a ground program keeps none.
template<datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void print_statistics(const datalog::ProgramWorkspace<GroundTag, AP, TP, CP>& /*workspace*/, std::string_view /*title*/)
{
}

/// Prints the statistics that `copies`, lifted workspaces of one program, kept, summed, under `title`.
template<datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void print_statistics(const urd::Store<urd::sequence<const datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>*>>& copies, std::string_view title)
{
    auto statistics = datalog::ProgramStatistics {};
    auto rules = urd::Store<urd::sequence<const datalog::RuleWorkspaces*>> {};
    for (const auto* workspace : copies)
    {
        statistics += workspace->statistics;
        rules.push_back(&workspace->engine.rules);
    }
    std::cout << "[" << title << "] Summary" << '\n';
    fmt::print(std::cout, "{}\n", statistics);
    datalog::print_rule_statistics(rules);
}

template<datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void print_statistics(const datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace, std::string_view title)
{
    auto one = urd::Store<urd::sequence<const datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>*>> {};
    one.push_back(&workspace);
    print_statistics(one, title);
}

/// Adds the statistics of a worker's workspace to `workspace`'s: a ground program keeps none.
template<datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void absorb_statistics(datalog::ProgramWorkspace<GroundTag, AP, TP, CP>& /*workspace*/, const datalog::ProgramWorkspace<GroundTag, AP, TP, CP>& /*worker*/)
{
}

template<datalog::AnnotationPolicyConcept AP, datalog::TerminationPolicyConcept TP, datalog::RuleCostPolicyConcept CP>
void absorb_statistics(datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace, const datalog::ProgramWorkspace<LiftedTag, AP, TP, CP>& worker)
{
    workspace.statistics += worker.statistics;
    datalog::absorb_rule_statistics(workspace.engine.rules, worker.engine.rules);
}

}  // namespace tyr::planning

#endif
