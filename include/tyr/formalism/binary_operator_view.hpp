// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_BINARY_OPERATOR_VIEW_HPP_
#define TYR_FORMALISM_BINARY_OPERATOR_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <fmt/base.h>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::formalism::OperatorKind O, typename V>
struct view_mixin<::tyr::formalism::BinaryOperator<T, O>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto operation() const noexcept { return self().template member<&urd::record_of<V>::operation>(); }

    auto left_operand() const noexcept { return self().template member<&urd::record_of<V>::left_operand>(); }

    auto right_operand() const noexcept { return self().template member<&urd::record_of<V>::right_operand>(); }
};
}  // namespace urd

/// A binary arithmetic expression (+ a b), or a numeric comparison (>= a b); != is (not (= a b)).
template<tyr::TaskKind T, tyr::formalism::OperatorKind O>
struct fmt::formatter<urd::index_view<tyr::formalism::BinaryOperator<T, O>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::BinaryOperator<T, O>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
