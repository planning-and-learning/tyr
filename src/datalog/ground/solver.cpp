// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/solver.hpp"

#include "../solver_impl.hpp"
#include "scheduler_impl.hpp"
#include "tyr/datalog/cost_buckets.hpp"
#include "tyr/datalog/ground/contexts/program.hpp"
#include "tyr/datalog/ground/rule_instance.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/rule_evaluation.hpp"

#include <concepts>
#include <ranges>
#include <utility>

namespace tyr::datalog
{

namespace
{
/// The heads of a ground rule, of each mutable fact kind, as the keys of their rows, which key the predicate annotations.
struct GroundRuleHeads
{
    formalism::RuleView<GroundTag> rule;

    template<formalism::FactKind F>
    [[nodiscard]] auto get() const noexcept
    {
        return rule.template heads<F>() | std::views::transform([](auto head) { return head.row().index(); });
    }
};
}

template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
class SolverPolicy<GroundTag, AP, TP, CP>
{
public:
    explicit SolverPolicy(ProgramExecutionContext<GroundTag, AP, TP, CP>& ctx) : m_ctx(&ctx) {}

    bool next_stratum() noexcept { return scheduler().next_stratum(); }

    /// Fires every ready rule, each once: its conditions are all committed, so it fires with their aggregated cost, its
    /// support. Its heads go to the cost buckets; none is committed here, so no rule becomes ready while they fire.
    bool generate_updates(CostBuckets& cost_buckets, PendingPredicateAchieverFamily<GroundTag>& pending_achievers)
    {
        auto& ready = scheduler().ready();
        for (const auto rule : ready)  // in program order (Scheduler::ready)
            fire(scheduler().rule(rule), cost_buckets, pending_achievers);
        ready.clear();
        return false;
    }

    Scheduler<GroundTag>& scheduler() noexcept { return m_ctx->out().scheduler(); }

private:
    void fire(formalism::RuleView<GroundTag> rule, CostBuckets& pending_heads, PendingPredicateAchieverFamily<GroundTag>& pending_achievers)
    {
        auto& out = m_ctx->out();
        auto updates = scheduler().buffers().template draw<PredicateHeadUpdateFamily<GroundTag>>();
        auto annotations = scheduler().buffers().template draw<StagedPredicateAnnotation<GroundTag>>();
        const auto fact_sets = FactSets { m_ctx->in().facts().fact_sets, out.facts().fact_sets };
        auto input = make_rule_update_input(RuleInstance<GroundTag>(rule), fact_sets, out.annotations(), out.annotation_policy(), out.cost_policy());
        const auto heads = GroundRuleHeads { rule };
        const auto result = fire_propositional_update(heads, input, *updates, *annotations, scheduler().support(rule));
        if (result.status == RuleUpdateStatus::Completed)
            ++scheduler().statistics().num_rules_fired;

        reduce_predicate_head_updates(*updates, out.annotation_policy(), fact_sets, *annotations, out.annotations(), pending_heads, pending_achievers);
    }

    ProgramExecutionContext<GroundTag, AP, TP, CP>* m_ctx;
};

template void compute_model(ProgramExecutionContext<GroundTag, NoAnnotationPolicy, NoTerminationPolicy, RuleCostPolicy>& ctx);
template void compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy, RuleCostPolicy>& ctx);
template void
compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy, RuleCostPolicy>& ctx);
template void compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy, RuleCostPolicy>& ctx);
template void
compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy, RuleCostPolicy>& ctx);
template void compute_model(
    ProgramExecutionContext<GroundTag, MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>, TerminationPolicy, RuleCostPolicy>&
        ctx);
template void
compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx);
template void compute_model(
    ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx);
template void
compute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx);
template void compute_model(
    ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx);
template void compute_model(ProgramExecutionContext<GroundTag,
                                                    MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>,
                                                    TerminationPolicy,
                                                    RuleCostOverridePolicy<GroundTag>>& ctx);
template void compute_model(ProgramExecutionContext<GroundTag,
                                                    MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>,
                                                    NoTerminationPolicy,
                                                    RuleCostOverridePolicy<GroundTag>>& ctx);

template void execute_model(ProgramExecutionContext<GroundTag, NoAnnotationPolicy, NoTerminationPolicy, RuleCostPolicy>& ctx,
                            ygg::ExecutionContext& execution_context);
template void execute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy, RuleCostPolicy>& ctx,
                            ygg::ExecutionContext& execution_context);
template void execute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy, RuleCostPolicy>& ctx,
                            ygg::ExecutionContext& execution_context);
template void execute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy, RuleCostPolicy>& ctx,
                            ygg::ExecutionContext& execution_context);
template void execute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy, RuleCostPolicy>& ctx,
                            ygg::ExecutionContext& execution_context);
template void execute_model(
    ProgramExecutionContext<GroundTag, MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>, TerminationPolicy, RuleCostPolicy>& ctx,
    ygg::ExecutionContext& execution_context);
template void
execute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx,
              ygg::ExecutionContext& execution_context);
template void execute_model(
    ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx,
    ygg::ExecutionContext& execution_context);
template void
execute_model(ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx,
              ygg::ExecutionContext& execution_context);
template void execute_model(
    ProgramExecutionContext<GroundTag, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy, RuleCostOverridePolicy<GroundTag>>& ctx,
    ygg::ExecutionContext& execution_context);
template void execute_model(ProgramExecutionContext<GroundTag,
                                                    MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>,
                                                    TerminationPolicy,
                                                    RuleCostOverridePolicy<GroundTag>>& ctx,
                            ygg::ExecutionContext& execution_context);
template void execute_model(ProgramExecutionContext<GroundTag,
                                                    MinCostAnnotationWithAchieversPolicy<GroundTag, MaxAggregation>,
                                                    NoTerminationPolicy,
                                                    RuleCostOverridePolicy<GroundTag>>& ctx,
                            ygg::ExecutionContext& execution_context);
}
