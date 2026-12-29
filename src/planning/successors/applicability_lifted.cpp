// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/applicability_lifted.hpp"

#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#ifndef TYR_HEADER_INSTANTIATION

namespace tyr::planning
{

// NumericEffectView

template ygg::float_t evaluate(formalism::NumericEffectView<LiftedTag, formalism::FluentTag> element, const ApplicabilityContext& context);
template ygg::float_t evaluate(formalism::NumericEffectView<LiftedTag, formalism::TotalCostTag> element, const ApplicabilityContext& context);

/**
 * is_applicable
 */

// LiteralListView

template bool is_applicable(formalism::LiteralListView<LiftedTag, formalism::StaticTag> elements, const ApplicabilityContext& context);
template bool is_applicable(formalism::LiteralListView<LiftedTag, formalism::FluentTag> elements, const ApplicabilityContext& context);
template bool is_applicable(formalism::LiteralListView<LiftedTag, formalism::DerivedTag> elements, const ApplicabilityContext& context);

}

#endif
