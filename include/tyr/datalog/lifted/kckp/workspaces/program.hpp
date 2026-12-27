// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_KCKP_WORKSPACES_PROGRAM_HPP_
#define TYR_DATALOG_LIFTED_KCKP_WORKSPACES_PROGRAM_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/lifted/kckp/assignment_sets.hpp"
#include "tyr/datalog/lifted/kckp/workspaces/rule.hpp"
#include "tyr/datalog/statistics/rule.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/analysis/program_analysis.hpp"
#include "tyr/formalism/datalog/analysis/variable_domains.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <memory>
#include <optional>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::datalog
{

/// The workspaces of the rules of relation kind R, by rule index (none for a rule without one).
using RuleWorkspaces = urd::Sequence<std::unique_ptr<RuleWorkspace<LiftedTag>>>;

using ConstRuleWorkspaces = urd::Sequence<std::optional<ConstRuleWorkspace<LiftedTag>>>;

/// The KCKP engine's part of a program that every evaluation shares: the static facts' assignment sets and each
/// rule's const workspace (by rule index; none for rules the program does not evaluate).
struct ConstKCKPWorkspace
{
    TaggedAssignmentSets<formalism::StaticTag> assignment_sets;
    ConstRuleWorkspaces rules;

    ConstKCKPWorkspace(formalism::ProgramView<LiftedTag> program,
                       formalism::Repository& program_repository,
                       formalism::analysis::ProgramAnalysis& analysis,
                       const TaggedFactSets<formalism::StaticTag>& static_fact_sets);
};

/// The KCKP engine's part of an evaluation: the assignment sets of the facts of each mutable kind (KCKP's index over the
/// facts, rebuilt from them when an evaluation starts and kept in step as facts are committed) and each rule's workspace.
struct KCKPWorkspace
{
    MutableAssignmentSets assignment_sets;
    RuleWorkspaces rules;

    KCKPWorkspace(const ConstKCKPWorkspace& const_workspace,
                  formalism::ProgramView<LiftedTag> program,
                  const formalism::analysis::ProgramVariableDomains& domains,
                  const MutableFactSets& fact_sets);

    /// Forgets the rules' evaluation state.
    void clear();
};

/// The aggregated statistics of the rules and of their workers, each rule's summed over `copies`, the rule workspaces of
/// copies of the same program.
[[nodiscard]] std::pair<AggregatedRuleStatistics, AggregatedRuleWorkerStatistics> aggregate_rule_statistics(const urd::Sequence<const RuleWorkspaces*>& copies);

/// Adds the statistics of `from`, the rule workspaces of a copy of the same program (a parallel search worker's),
/// rule by rule into `into`.
void absorb_rule_statistics(RuleWorkspaces& into, const RuleWorkspaces& from);

}

#endif
