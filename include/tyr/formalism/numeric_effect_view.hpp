// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_NUMERIC_EFFECT_VIEW_HPP_
#define TYR_FORMALISM_NUMERIC_EFFECT_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_view.hpp"

#include <fmt/base.h>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::formalism::NumericEffectFactKind F, typename V>
struct view_mixin<::tyr::formalism::NumericEffect<T, F>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto operation() const noexcept { return self().template member<&urd::record_of<V>::operation>(); }

    auto fterm() const noexcept { return self().template member<&urd::record_of<V>::fterm>(); }

    auto fexpr() const noexcept { return self().template member<&urd::record_of<V>::fexpr>(); }
};
}  // namespace urd

/// A numeric effect: (increase term expression).
template<tyr::TaskKind T, tyr::formalism::FactKind F>
struct fmt::formatter<urd::index_view<tyr::formalism::NumericEffect<T, F>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::NumericEffect<T, F>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
