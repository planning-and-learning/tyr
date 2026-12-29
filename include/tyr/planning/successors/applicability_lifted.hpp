// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_APPLICABILITY_LIFTED_HPP_
#define TYR_PLANNING_SUCCESSORS_APPLICABILITY_LIFTED_HPP_

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/expression_fold.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/grounder.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/applicability_lifted_decl.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <iterator>
#include <limits>
#include <numeric>
#include <stdexcept>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{

/**
 * evaluate
 */

inline ygg::float_t evaluate(ygg::float_t element, const ApplicabilityContext&) { return element; }

inline ygg::float_t evaluate(formalism::FunctionTermView<LiftedTag, formalism::StaticTag> element, const ApplicabilityContext& context)
{
    const auto fterm_or_nullopt = formalism::try_ground(element, context.grounder());
    if (!fterm_or_nullopt.has_value())
        return std::numeric_limits<ygg::float_t>::quiet_NaN();

    return context.state().task().static_state().get(*fterm_or_nullopt);
}

inline ygg::float_t evaluate(formalism::FunctionTermView<LiftedTag, formalism::FluentTag> element, const ApplicabilityContext& context)
{
    const auto fterm_or_nullopt = formalism::try_ground(element, context.grounder());
    if (!fterm_or_nullopt.has_value())
        return std::numeric_limits<ygg::float_t>::quiet_NaN();

    return context.state().numeric_storage().get(fterm_or_nullopt->index());
}

inline ygg::float_t evaluate(formalism::FunctionTermView<LiftedTag, formalism::TotalCostTag> /*element*/, const ApplicabilityContext& context)
{ return context.state().accumulators().total_cost; }

inline ygg::float_t evaluate(formalism::FunctionTermView<LiftedTag, formalism::TotalTimeTag> /*element*/, const ApplicabilityContext& context)
{ return context.state().accumulators().total_time; }

/**
 * is_applicable
 */

inline bool is_applicable(formalism::LiteralView<LiftedTag, formalism::StaticTag> element, const ApplicabilityContext& context)
{
    const auto atom_or_nullopt = formalism::try_ground(element.atom(), context.grounder());
    if (!atom_or_nullopt.has_value())
        return !element.polarity();

    return context.state().task().static_state().test(*atom_or_nullopt) == element.polarity();
}

inline bool is_applicable(formalism::LiteralView<LiftedTag, formalism::FluentTag> element, const ApplicabilityContext& context)
{
    const auto atom_or_nullopt = formalism::try_ground(element.atom(), context.grounder());
    if (!atom_or_nullopt.has_value())
        return !element.polarity();

    const auto fact_or_nullopt = context.fdr().fact(*atom_or_nullopt);

    if (!fact_or_nullopt.has_value())
        return !element.polarity();

    const auto& fact = *fact_or_nullopt;
    return (context.state().fact_storage().get(fact.variable().index()) == fact.value()) == element.polarity();
}

inline bool is_applicable(formalism::LiteralView<LiftedTag, formalism::DerivedTag> element, const ApplicabilityContext& context)
{
    const auto atom_or_nullopt = formalism::try_ground(element.atom(), context.grounder());
    if (!atom_or_nullopt.has_value())
        return !element.polarity();

    return context.state().atom_storage().test(atom_or_nullopt->index()) == element.polarity();
}

/// The function term a numeric effect writes, grounded: an assignment grounds it where it is new, any other effect
/// writes nothing where it is undefined.
inline std::optional<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>>
written_term(formalism::NumericEffectView<LiftedTag, formalism::FluentTag> element, const ApplicabilityContext& context)
{
    const auto fterm = formalism::try_ground(element.fterm(), context.grounder());
    if (fterm.has_value())
        return fterm->index();
    if (element.operation() == formalism::NumericEffectOperatorKind::Assign)
        return formalism::ground(element.fterm(), context.grounder()).first.index();
    return std::nullopt;
}

// ConjunctiveCondition

inline bool is_applicable(formalism::ConjunctiveConditionView<LiftedTag> element, const ApplicabilityContext& context)
{
    return is_applicable(element.literals(formalism::StaticTag {}), context)                                                                           //
           && is_applicable(element.literals(formalism::FluentTag {}), context) && is_applicable(element.literals(formalism::DerivedTag {}), context)  //
           && is_applicable(element.numeric_constraints(), context);
}

}

#ifndef TYR_HEADER_INSTANTIATION

namespace tyr::planning
{
// NumericEffectView

extern template ygg::float_t evaluate(formalism::NumericEffectView<LiftedTag, formalism::FluentTag> element, const ApplicabilityContext& context);
extern template ygg::float_t evaluate(formalism::NumericEffectView<LiftedTag, formalism::TotalCostTag> element, const ApplicabilityContext& context);

/**
 * is_applicable
 */

// LiteralListView

extern template bool is_applicable(formalism::LiteralListView<LiftedTag, formalism::StaticTag> elements, const ApplicabilityContext& context);
extern template bool is_applicable(formalism::LiteralListView<LiftedTag, formalism::FluentTag> elements, const ApplicabilityContext& context);
extern template bool is_applicable(formalism::LiteralListView<LiftedTag, formalism::DerivedTag> elements, const ApplicabilityContext& context);

}

#endif

#endif
