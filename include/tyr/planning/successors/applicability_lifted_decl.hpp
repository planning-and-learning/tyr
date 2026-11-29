// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_APPLICABILITY_LIFTED_DECL_HPP_
#define TYR_PLANNING_SUCCESSORS_APPLICABILITY_LIFTED_DECL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"

namespace tyr::planning
{
class ApplicabilityContext
{
public:
    ApplicabilityContext(const StateContext<LiftedTag>& state,
                         formalism::GroundingContext<formalism::Builder, formalism::Repository>& grounder,
                         const formalism::FDRContext& fdr) :
        m_state(&state),
        m_grounder(&grounder),
        m_fdr(&fdr)
    {
    }

    [[nodiscard]] const StateContext<LiftedTag>& state() const noexcept { return *m_state; }

    [[nodiscard]] formalism::GroundingContext<formalism::Builder, formalism::Repository>& grounder() const noexcept { return *m_grounder; }

    [[nodiscard]] const formalism::FDRContext& fdr() const noexcept { return *m_fdr; }

private:
    const StateContext<LiftedTag>* m_state;
    formalism::GroundingContext<formalism::Builder, formalism::Repository>* m_grounder;
    const formalism::FDRContext* m_fdr;
};
}

#endif