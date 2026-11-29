// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_APPLICABILITY_LIFTED_DECL_HPP_
#define TYR_DATALOG_APPLICABILITY_LIFTED_DECL_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"

#include <memory>

namespace tyr::datalog
{
class ApplicabilityContext
{
public:
    ApplicabilityContext(const FactSets& fact_sets, formalism::GroundingContext<formalism::Builder, formalism::Repository>& grounder) :
        m_fact_sets(&fact_sets),
        m_grounder(std::addressof(grounder))
    {
    }  // no operator& lookup: the builder's records need not be complete here

    [[nodiscard]] const FactSets& fact_sets() const noexcept { return *m_fact_sets; }

    [[nodiscard]] formalism::GroundingContext<formalism::Builder, formalism::Repository>& grounder() const noexcept { return *m_grounder; }

private:
    const FactSets* m_fact_sets;
    formalism::GroundingContext<formalism::Builder, formalism::Repository>* m_grounder;
};
}

#endif
