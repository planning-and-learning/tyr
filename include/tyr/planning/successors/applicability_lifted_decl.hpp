// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_APPLICABILITY_LIFTED_DECL_HPP_
#define TYR_PLANNING_SUCCESSORS_APPLICABILITY_LIFTED_DECL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/effect_binder.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"

namespace tyr::planning
{
class ApplicabilityContext
{
public:
    ApplicabilityContext(const ExtendedStateContext<LiftedTag>& state,
                         formalism::GroundingContext<formalism::Builder, formalism::Repository>& grounder,
                         const formalism::FDRContext& fdr) :
        m_state(&state),
        m_grounder(&grounder),
        m_fdr(&fdr)
    {
    }

    [[nodiscard]] const ExtendedStateContext<LiftedTag>& state() const noexcept { return *m_state; }

    [[nodiscard]] formalism::GroundingContext<formalism::Builder, formalism::Repository>& grounder() const noexcept { return *m_grounder; }

    [[nodiscard]] const formalism::FDRContext& fdr() const noexcept { return *m_fdr; }

private:
    const ExtendedStateContext<LiftedTag>* m_state;
    formalism::GroundingContext<formalism::Builder, formalism::Repository>* m_grounder;
    const formalism::FDRContext* m_fdr;
};

template<>
struct ElementKind<ApplicabilityContext>
{
    static constexpr bool defined = true;
    using type = LiftedTag;
};

/// The state a context reads: an ApplicabilityContext's state's.
inline const StateContext<LiftedTag>& state_context_of(const ApplicabilityContext& context) noexcept { return context.state(); }

/// What conditions and effects evaluate in, in the state of `state` with `binder`'s binding: the state context itself
/// (ground), or an ApplicabilityContext over the grounder (lifted). `state` must outlive it.
template<TaskKind StateKind>
const ExtendedStateContext<StateKind>& context_of(const ExtendedStateContext<StateKind>& state, formalism::Binder<GroundTag> /*binder*/)
{ return state; }  // NOLINT(bugprone-return-const-ref-from-parameter): `state` outlives the context, as documented

inline ApplicabilityContext context_of(const ExtendedStateContext<LiftedTag>& state, formalism::Binder<LiftedTag> binder)
{ return ApplicabilityContext { state, *binder.grounder, *binder.fdr }; }
}

#endif