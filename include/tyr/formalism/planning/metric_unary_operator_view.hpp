// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_UNARY_OPERATOR_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_UNARY_OPERATOR_VIEW_HPP_

#include "tyr/formalism/declarations.hpp"

#include <fmt/base.h>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::MetricUnaryOperator, V>
{
    auto operation() const noexcept { return member<&record_of<V>::operation>(*this); }

    auto operand() const noexcept { return member<&record_of<V>::operand>(*this); }
};
}  // namespace urd

/// A metric's unary arithmetic expression: (- e).
template<>
struct fmt::formatter<urd::index_view<tyr::formalism::MetricUnaryOperator, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::MetricUnaryOperator, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
