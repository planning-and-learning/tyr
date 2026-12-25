// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_VARIABLE_VIEW_HPP_
#define TYR_FORMALISM_VARIABLE_VIEW_HPP_

#include "tyr/formalism/declarations.hpp"

#include <fmt/base.h>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::Variable, V>
{
    const auto& name() const noexcept { return member<&record_of<V>::name>(*this); }
};
}  // namespace urd

/// A variable: its name (?x).
template<>
struct fmt::formatter<urd::index_view<tyr::formalism::Variable, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Variable, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
