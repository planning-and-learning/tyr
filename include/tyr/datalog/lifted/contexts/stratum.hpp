// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_CONTEXTS_STRATUM_HPP_
#define TYR_DATALOG_LIFTED_CONTEXTS_STRATUM_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/declarations.hpp"

namespace tyr::datalog
{
template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
struct StratumExecutionContext
{
    class In
    {
    public:
        explicit In(const ProgramExecutionContext<LiftedTag, AP, TP, CP>& ctx) : m_ctx(&ctx) {}

        [[nodiscard]] const auto& program() const noexcept { return m_ctx->in(); }

        [[nodiscard]] bool is_single_threaded() const noexcept { return m_ctx->is_single_threaded(); }

    private:
        const ProgramExecutionContext<LiftedTag, AP, TP, CP>* m_ctx;
    };

    class Out
    {
    public:
        Out(Scheduler<LiftedTag>& scheduler, ProgramExecutionContext<LiftedTag, AP, TP, CP>& ctx) : m_scheduler(&scheduler), m_ctx(&ctx) {}

        auto& scheduler() noexcept { return *m_scheduler; }

        auto& program() noexcept { return m_ctx->out(); }

        auto& program_context() noexcept { return *m_ctx; }

    private:
        Scheduler<LiftedTag>* m_scheduler;
        ProgramExecutionContext<LiftedTag, AP, TP, CP>* m_ctx;
    };

    StratumExecutionContext(Scheduler<LiftedTag>& scheduler, ProgramExecutionContext<LiftedTag, AP, TP, CP>& ctx) : m_in(ctx), m_out(scheduler, ctx) {}

    [[nodiscard]] const auto& in() const noexcept { return m_in; }

    auto& out() noexcept { return m_out; }

private:
    In m_in;
    Out m_out;
};
}

#endif
