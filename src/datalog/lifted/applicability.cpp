// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/datalog/applicability.hpp"

#ifndef TYR_HEADER_INSTANTIATION

namespace tyr::datalog
{

template ygg::ClosedInterval<ygg::float_t> evaluate(formalism::FunctionTermView<GroundTag, formalism::StaticTag> element, const FactSets& fact_sets);
template ygg::ClosedInterval<ygg::float_t> evaluate(formalism::FunctionTermView<GroundTag, formalism::FluentTag> element, const FactSets& fact_sets);

/**
 * is_applicable
 */

template bool is_applicable(formalism::LiteralView<GroundTag, formalism::StaticTag> element, const FactSets& fact_sets);
template bool is_applicable(formalism::LiteralView<GroundTag, formalism::FluentTag> element, const FactSets& fact_sets);
template bool is_applicable(formalism::LiteralView<GroundTag, formalism::DerivedTag> element, const FactSets& fact_sets);

template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::StaticTag> elements, const FactSets& fact_sets);
template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::FluentTag> elements, const FactSets& fact_sets);
template bool is_applicable(formalism::LiteralListView<GroundTag, formalism::DerivedTag> elements, const FactSets& fact_sets);

// GroundConjunctiveCondition

// GroundRule

}

#endif
