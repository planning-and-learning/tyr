// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_MULTI_OPERATOR_VIEW_HPP_
#define TYR_FORMALISM_MULTI_OPERATOR_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <fmt/base.h>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::formalism::OperatorKind O, typename V>
struct view_mixin<::tyr::formalism::MultiOperator<T, O>, V>
{
    auto operation() const noexcept { return member<&record_of<V>::operation>(*this); }

    auto operands() const noexcept { return member<&record_of<V>::operands>(*this); }
};
}  // namespace urd

/// An arithmetic expression over several arguments: (+ a b c).
template<tyr::TaskKind T, tyr::formalism::OperatorKind O>
struct fmt::formatter<urd::index_view<tyr::formalism::MultiOperator<T, O>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::MultiOperator<T, O>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
