// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_FUNCTION_TERM_VALUE_VIEW_HPP_
#define TYR_FORMALISM_FUNCTION_TERM_VALUE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <fmt/base.h>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::formalism::FactKind F, typename V>
struct view_mixin<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, F>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto fterm() const noexcept { return self().template member<&urd::record_of<V>::fterm>(); }

    auto value() const noexcept { return self().template member<&urd::record_of<V>::value>(); }
};
}  // namespace urd

/// A function term's initial value: (= term value).
template<tyr::TaskKind T, tyr::formalism::FactKind F>
struct fmt::formatter<urd::index_view<tyr::formalism::FunctionTermValue<T, F>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::FunctionTermValue<T, F>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
