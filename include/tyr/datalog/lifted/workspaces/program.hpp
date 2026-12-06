// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_WORKSPACES_PROGRAM_HPP_
#define TYR_DATALOG_LIFTED_WORKSPACES_PROGRAM_HPP_

#include "tyr/datalog/cost_buckets.hpp"
#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/lifted/kckp/workspaces/program.hpp"
#include "tyr/datalog/lifted/scheduler.hpp"
#include "tyr/datalog/lifted/workspaces/facts.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/datalog/statistics/program.hpp"
#include "tyr/formalism/repository.hpp"

#include <cassert>
#include <memory>
#include <optional>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/family.hpp>

namespace tyr::datalog
{

template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
struct ProgramWorkspace<LiftedTag, AP, TP, CP>
{
    const ConstProgramWorkspace<LiftedTag>* const_workspace;
    const formalism::Repository* program_repository;
    /// Holds what evaluation derives; the program's repository is its parent.
    formalism::RepositoryPtr workspace_repository;

    FactsWorkspace<LiftedTag> facts;

    AP annotation_policy;
    PredicateAnnotations<LiftedTag> annotations;
    PredicateAnnotations<LiftedTag, true> delta_annotations;

    TP tp;
    CP cost_policy;
    CostBuckets cost_buckets;
    PendingPredicateAchieverFamily<LiftedTag> pending_achievers;

    /// The evaluation engine's own state (KCKP: assignment sets and rule workspaces).
    KCKPWorkspace engine;

    formalism::Builder planning_builder;
    formalism::Builder datalog_builder;

    urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat> binding;

    urd::Store<urd::sequence<Scheduler<LiftedTag>>> schedulers;

    ProgramStatistics statistics;

    explicit ProgramWorkspace(const Program<LiftedTag>& program, AP annotation_policy_ = AP(), TP tp_ = TP(), CP cost_policy_ = CP());
    ProgramWorkspace(Program<LiftedTag>&&, AP = AP(), TP = TP(), CP = CP()) = delete;

    /// Discards all evaluation-local views before clearing their repository. Call only while no
    /// evaluation is active.
    void reset_evaluation();

    void clear_costs() { cost_policy.clear(); }
};

template<>
struct ConstProgramWorkspace<LiftedTag>
{
    ConstFactsWorkspace<LiftedTag> facts;
    /// The evaluation engine's shared state (KCKP: static assignment sets and const rule workspaces).
    ConstKCKPWorkspace engine;

    explicit ConstProgramWorkspace(Program<LiftedTag>& program);
};

}

#endif
