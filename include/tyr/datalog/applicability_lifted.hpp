// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_APPLICABILITY_LIFTED_HPP_
#define TYR_DATALOG_APPLICABILITY_LIFTED_HPP_

#include "tyr/datalog/applicability_lifted_decl.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/grounder.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/numeric_expression_utils.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <utility>
#include <yggdrasil/core/closed_interval.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::datalog
{

/**
 * evaluate
 */

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> evaluate(formalism::FunctionTermView<LiftedTag, T> element, const ApplicabilityContext& context);

ygg::ClosedInterval<ygg::float_t> evaluate(formalism::FunctionExpressionView<LiftedTag> element, const ApplicabilityContext& context);

bool evaluate(formalism::BooleanOperatorView<LiftedTag> element, const ApplicabilityContext& context);

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> evaluate(formalism::NumericEffectView<LiftedTag, T> element, const ApplicabilityContext& context);

/**
 * is_applicable
 */

template<formalism::FactKind T>
bool is_applicable(formalism::LiteralView<LiftedTag, T> element, const ApplicabilityContext& context);

template<formalism::FactKind T>
bool is_applicable(formalism::LiteralListView<LiftedTag, T> elements, const ApplicabilityContext& context);

bool is_applicable(formalism::BooleanOperatorView<LiftedTag> element, const ApplicabilityContext& context);

bool is_applicable(formalism::BooleanOperatorListView<LiftedTag> elements, const ApplicabilityContext& context);

bool is_applicable(formalism::RuleBodyView<LiftedTag> element, const ApplicabilityContext& context);

/// Whether the literals and constraints of `element` over mutable facts hold: is_applicable without its static literals.
bool is_dynamically_applicable(formalism::RuleBodyView<LiftedTag> element, const ApplicabilityContext& context);

bool is_applicable(formalism::RuleView<LiftedTag> element, const ApplicabilityContext& context);

/**
 * evaluate
 */

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> evaluate(formalism::FunctionTermView<LiftedTag, T> element, const ApplicabilityContext& context)
{
    const auto binding = try_ground_binding(element, context.grounder());
    if (!binding)
        return {};

    return value(context.fact_sets().template get<T>(), (*binding).index());
}

inline ygg::ClosedInterval<ygg::float_t> evaluate(formalism::FunctionExpressionView<LiftedTag> element, const ApplicabilityContext& context)
{
    return formalism::evaluate_numeric_expression(element, [&](const auto term) { return evaluate(term, context); });
}

inline bool evaluate(formalism::BooleanOperatorView<LiftedTag> element, const ApplicabilityContext& context)
{
    return formalism::evaluate_numeric_expression(element, [&](const auto term) { return evaluate(term, context); });
}

template<formalism::FactKind T>
ygg::ClosedInterval<ygg::float_t> evaluate(formalism::NumericEffectView<LiftedTag, T> element, const ApplicabilityContext& context)
{
    return formalism::evaluate_numeric_effect(element, [&](const auto term) { return evaluate(term, context); });
}

/**
 * is_applicable
 */

template<formalism::FactKind T>
bool is_applicable(formalism::LiteralView<LiftedTag, T> element, const ApplicabilityContext& context)
{
    const auto binding = try_ground_binding(element.atom(), context.grounder());
    if (!binding)
        return !element.polarity();

    return contains(context.fact_sets().template get<T>(), (*binding).index()) == element.polarity();
}

template<formalism::FactKind T>
bool is_applicable(formalism::LiteralListView<LiftedTag, T> elements, const ApplicabilityContext& context)
{
    return std::all_of(elements.begin(), elements.end(), [&](auto&& arg) { return is_applicable(arg, context); });
}

inline bool is_applicable(formalism::BooleanOperatorView<LiftedTag> element, const ApplicabilityContext& context) { return evaluate(element, context); }

inline bool is_applicable(formalism::BooleanOperatorListView<LiftedTag> elements, const ApplicabilityContext& context)
{
    return std::all_of(elements.begin(), elements.end(), [&](auto&& arg) { return is_applicable(arg, context); });
}

inline bool is_applicable(formalism::RuleBodyView<LiftedTag> element, const ApplicabilityContext& context)
{
    return is_applicable(element.template literals<formalism::StaticTag>(), context)      //
           && is_applicable(element.template literals<formalism::FluentTag>(), context)   //
           && is_applicable(element.template literals<formalism::DerivedTag>(), context)  //
           && is_applicable(element.numeric_constraints(), context);
}

inline bool is_dynamically_applicable(formalism::RuleBodyView<LiftedTag> element, const ApplicabilityContext& context)
{
    return is_applicable(element.template literals<formalism::FluentTag>(), context)
           && is_applicable(element.template literals<formalism::DerivedTag>(), context) && is_applicable(element.numeric_constraints(), context);
}

inline bool is_applicable(formalism::RuleView<LiftedTag> element, const ApplicabilityContext& context) { return is_applicable(element.body(), context); }

}

#ifndef TYR_HEADER_INSTANTIATION

namespace tyr::datalog
{
extern template bool is_applicable(formalism::LiteralView<LiftedTag, formalism::StaticTag> element, const ApplicabilityContext& context);
extern template bool is_applicable(formalism::LiteralView<LiftedTag, formalism::FluentTag> element, const ApplicabilityContext& context);
extern template bool is_applicable(formalism::LiteralView<LiftedTag, formalism::DerivedTag> element, const ApplicabilityContext& context);

extern template bool is_applicable(formalism::LiteralListView<LiftedTag, formalism::StaticTag> elements, const ApplicabilityContext& context);
extern template bool is_applicable(formalism::LiteralListView<LiftedTag, formalism::FluentTag> elements, const ApplicabilityContext& context);
extern template bool is_applicable(formalism::LiteralListView<LiftedTag, formalism::DerivedTag> elements, const ApplicabilityContext& context);

extern template ygg::ClosedInterval<ygg::float_t> evaluate(formalism::NumericEffectView<LiftedTag, formalism::FluentTag> element,
                                                           const ApplicabilityContext& context);
}

#endif

#endif
