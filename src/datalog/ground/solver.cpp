// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/solver.hpp"

#include "../solver_impl.hpp"
#include "scheduler_impl.hpp"
#include "tyr/datalog/cost_buckets.hpp"
#include "tyr/datalog/ground/contexts/program.hpp"
#include "tyr/datalog/ground/rule_instance.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/policies/annotation.hpp"

#include <boost/mp11.hpp>

namespace tyr::datalog
{

template<AnnotationPolicyConcept<GroundTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<GroundTag> CP>
class SolverPolicy<GroundTag, AP, TP, CP>
{
public:
    explicit SolverPolicy(ProgramExecutionContext<GroundTag, AP, TP, CP>& ctx) : m_ctx(&ctx) {}

    bool next_stratum() noexcept { return scheduler().next_stratum(); }

    /// Generates the updates of every ready rule, each once and with its final cost: its conditions are all committed.
    /// No update is staged, as the lifted rules' are, which run in parallel. No head is committed here, so no rule becomes
    /// ready meanwhile.
    void generate_updates(CostBuckets& cost_buckets, PendingPredicateAchieverFamily<GroundTag>& pending_achievers)
    {
        auto& ready = scheduler().ready();
        for (const auto rule : ready)  // in program order (Scheduler::ready)
            if (generate(rule, cost_buckets, pending_achievers))
                ++scheduler().statistics().num_rules_fired;
        ready.clear();
    }

    Scheduler<GroundTag>& scheduler() noexcept { return m_ctx->out().scheduler(); }

private:
    /// Offers the rule's heads its cost; a head it makes cheaper moves to the bucket of that cost. False where it does
    /// nothing: no head gets cheaper, nor are achievers recorded.
    bool generate(urd::index<formalism::Rule<GroundTag>> rule, CostBuckets& cost_buckets, PendingPredicateAchieverFamily<GroundTag>& pending_achievers)
    {
        auto& out = m_ctx->out();
        const auto& effects = m_ctx->in().effects();
        if constexpr (AP::stores_annotations)
        {
            const auto credit = out.cost_policy().cost(RuleInstance<GroundTag>(scheduler().rule(rule)));
            const auto witness = WitnessAnnotation<GroundTag>(rule, scheduler().support(rule) + reduce_cost(effects.cost(rule), credit));
            auto updated = AP::records_propositional_achievers;
            boost::mp11::mp_for_each<MutableTags>(
                [&]<typename F>(F)
                {
                    for (const auto head : effects.template heads<F>(rule))
                    {
                        if constexpr (AP::records_propositional_achievers)
                            insert_pending_achiever(pending_achievers, PredicateAchiever<GroundTag, F> { head, witness });
                        if (const auto update = out.annotation_policy().publish_annotation(head, witness, out.annotations()))
                        {
                            cost_buckets.update(*update, head);
                            updated = true;
                        }
                    }
                });
            return updated;
        }
        else
        {
            boost::mp11::mp_for_each<MutableTags>(
                [&]<typename F>(F kind)
                {
                    for (const auto head : effects.template heads<F>(rule))
                        if (!contains(out.facts().fact_sets.get(kind), head))
                            cost_buckets.insert(static_cast<Cost>(0), head);
                });
            return true;
        }
    }

    ProgramExecutionContext<GroundTag, AP, TP, CP>* m_ctx;
};

template void compute_model(ProgramExecutionContext<GroundTag, NoAnnotationPolicy, NoTerminationPolicy, RuleCostPolicy>& ctx);
template void compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy, RuleCostPolicy>& ctx);
template void compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy, RuleCostPolicy>& ctx);
template void compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy, RuleCostPolicy>& ctx);
template void compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy, RuleCostPolicy>& ctx);
template void
compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>, TerminationPolicy, RuleCostPolicy>& ctx);
template void
compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx);
template void
compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx);
template void
compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx);
template void
compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx);
template void compute_model(
    ProgramExecutionContext<GroundTag, MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>, TerminationPolicy, RuleCostOverridePolicy<GroundTag>>&
        ctx);
template void compute_model(
    ProgramExecutionContext<GroundTag, MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<GroundTag>>&
        ctx);

}
