// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PREFERENCE_VIEW_HPP_
#define TYR_FORMALISM_PREFERENCE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/preference_data.hpp"

#include <fmt/base.h>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::Preference, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    decltype(auto) name() const noexcept { return self().template member<&urd::record_of<V>::name>(); }
};
}  // namespace urd

/// A preference as a metric reads it: (is-violated name).
template<>
struct fmt::formatter<urd::index_view<tyr::formalism::Preference, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Preference, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
