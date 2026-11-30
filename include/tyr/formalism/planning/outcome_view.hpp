// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_OUTCOME_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_OUTCOME_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/outcome_data.hpp"

#include <fmt/base.h>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::NatureEnvironment E, typename V>
struct view_mixin<::tyr::formalism::Outcome<T, E>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto effects() const noexcept { return self().template member<&urd::record_of<V>::effects>(); }

    auto choices() const noexcept { return self().template member<&urd::record_of<V>::choices>(); }
};
}  // namespace urd

/// An outcome of a choice of nature: (and effects... choices...), its effects as conditional effects, then its nested choices.
template<tyr::TaskKind T, tyr::NatureEnvironment E>
struct fmt::formatter<urd::index_view<tyr::formalism::Outcome<T, E>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Outcome<T, E>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
