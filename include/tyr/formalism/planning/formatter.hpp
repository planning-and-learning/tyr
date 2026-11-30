// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_FORMATTER_HPP_
#define TYR_FORMALISM_PLANNING_FORMATTER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/formatter.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <cstddef>
#include <variant>
#include <fmt/base.h>
#include <urd/elements/view.hpp>
#include <utility>

namespace tyr::formalism
{
/// Writes a plan's step (std::pair<View, PlanFormatting>) as a plan file lists it.
struct PlanFormatting
{
};
}  // namespace tyr::formalism

/// A plan's step: (original-name original arguments...), as a plan file lists it; of any view of an action binding (an
/// interned row, a row being built, a row record).
template<typename V>
    requires urd::ViewOf<V, ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>>
struct fmt::formatter<std::pair<V, tyr::formalism::PlanFormatting>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const std::pair<V, tyr::formalism::PlanFormatting>& value, fmt::format_context& context) const
    {
        // Its relation in whichever form the row holds it; its objects through the row's repository (the relation's may
        // be a layer below the objects: a domain's).
        return urd::visit_view(value.first.relation(),
                               [&](const auto& variant)
                               {
                                   return std::visit(
                                       [&](const auto& concrete)
                                       {
                                           return tyr::formalism::visit_instantaneous(concrete,
                                                                                      [&](const auto& relation) { return format_step(relation, value.first, context); });
                                       },
                                       variant.variant());
                               });
    }

private:
    /// The step of the action `relation` (an action, a durative action's start) and the row `row` binds it with.
    template<typename A>
    static fmt::format_context::iterator format_step(const A& relation, const V& row, fmt::format_context& context)
    {
        auto out = fmt::format_to(context.out(), "({}", relation.original_name());
        // Its original arguments only: an action's row has further columns after them.
        for (std::size_t column = 0; column < relation.original_arity(); ++column)
            out = fmt::format_to(out, " {}", urd::resolve(row.template get<urd::index<tyr::formalism::Object>>(column), row.context()).name());
        return fmt::format_to(out, ")");
    }
};

/// A plan's step of a ground action: its binding's.
template<>
struct fmt::formatter<std::pair<tyr::formalism::ActionVariantView<tyr::GroundTag>, tyr::formalism::PlanFormatting>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const std::pair<tyr::formalism::ActionVariantView<tyr::GroundTag>, tyr::formalism::PlanFormatting>& value,
                                         fmt::format_context& context) const;
};

#endif
