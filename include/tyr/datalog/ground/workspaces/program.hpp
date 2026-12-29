// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_GROUND_WORKSPACES_PROGRAM_HPP_
#define TYR_DATALOG_GROUND_WORKSPACES_PROGRAM_HPP_

#include "tyr/datalog/cost_buckets.hpp"
#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/ground/scheduler.hpp"
#include "tyr/datalog/ground/workspaces/facts.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/formalism/datalog/analysis/stratification.hpp"
#include "tyr/formalism/repository.hpp"

#include <span>
#include <type_traits>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/jagged.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::datalog
{

/// The rules that wait on each fact of a mutable kind, a positive literal of their body.
struct GroundRuleDependencies
{
private:
    using Rules = urd::Sequence<urd::index<formalism::Rule<GroundTag>>>;

    template<typename F>
    using PreconditionToRules = DenseRelationMap<formalism::PredicateTag, F, Rules>;

public:
    MutableFamily<PreconditionToRules> precondition_to_rules;

    /// Sized for the predicates of each mutable kind of the program.
    explicit GroundRuleDependencies(formalism::ProgramView<GroundTag> program)
    {
        precondition_to_rules.for_each_tag([&](auto kind, auto& rules) { rules.initialize(program.predicates(kind).size()); });
    }

    /// The rules that wait on the fact, if any.
    template<formalism::FactKind F>
    [[nodiscard]] const Rules* find(formalism::PredicateRowKey<F> fact) const noexcept
    { return precondition_to_rules.get(F {}).find(fact); }
};

/// What firing each rule does, by rule index: its heads of each mutable kind, as the keys of their annotations, and its cost.
class GroundRuleEffects
{
private:
    template<typename F>
    using Heads = urd::Sequence<urd::Sequence<formalism::PredicateRowKey<F>>, urd::fixed_shape>;

public:
    /// The costs are those of the program's static function values, which `fact_sets` has.
    GroundRuleEffects(formalism::ProgramView<GroundTag> program, const FactSets& fact_sets);

    template<formalism::FactKind F>
    [[nodiscard]] std::span<const formalism::PredicateRowKey<F>> heads(urd::index<formalism::Rule<GroundTag>> rule) const noexcept
    { return m_heads.get(F {})[rule.value]; }

    [[nodiscard]] Cost cost(urd::index<formalism::Rule<GroundTag>> rule) const noexcept { return m_costs[rule.value]; }

private:
    MutableFamily<Heads> m_heads;
    urd::Sequence<Cost> m_costs;
};

template<>
struct ConstProgramWorkspace<GroundTag>
{
    formalism::ProgramView<GroundTag> program;
    ConstFactsWorkspace<GroundTag> facts;
    GroundRuleDependencies dependencies;
    GroundRuleEffects effects;
    formalism::analysis::RuleStrata<GroundTag> strata;

    explicit ConstProgramWorkspace(formalism::ProgramView<GroundTag> program);
};

template<AnnotationPolicyConcept<GroundTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<GroundTag> CP>
struct ProgramWorkspace<GroundTag, AP, TP, CP>
{
    const ConstProgramWorkspace<GroundTag>* const_workspace;
    FactsWorkspace<GroundTag> facts;
    AP annotation_policy;
    PredicateAnnotations<GroundTag> annotations;
    TP tp;
    CP cost_policy;
    CostBuckets cost_buckets;
    PendingPredicateAchieverFamily<GroundTag> pending_achievers;
    Scheduler<GroundTag> scheduler;
    formalism::Builder datalog_builder;

    explicit ProgramWorkspace(const ConstProgramWorkspace<GroundTag>& cws, AP annotation_policy_ = AP(), TP tp_ = TP(), CP cost_policy_ = CP()) :
        const_workspace(&cws),
        facts(cws.program, cws.program.context()),
        annotation_policy(std::move(annotation_policy_)),
        annotations(cws.program),
        tp(std::move(tp_)),
        cost_policy(std::move(cost_policy_)),
        scheduler(cws.program, cws.strata),
        datalog_builder()
    {
        if constexpr (AP::records_propositional_achievers)
            annotation_policy.initialize(cws.program);
    }

    explicit ProgramWorkspace(Program<GroundTag>& program, AP annotation_policy_ = AP(), TP tp_ = TP(), CP cost_policy_ = CP());

    /// Discards an earlier evaluation's facts, before this evaluation's input facts are inserted (the context made from the
    /// reset workspace resets the rest: ProgramExecutionContext::from_reset_workspace).
    void reset_evaluation() { facts.reset(); }

    void clear_costs() { cost_policy.clear(); }
};

}

#endif
