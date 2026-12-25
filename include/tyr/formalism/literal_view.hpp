// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_LITERAL_VIEW_HPP_
#define TYR_FORMALISM_LITERAL_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <fmt/base.h>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::formalism::FactKind F, typename V>
struct view_mixin<::tyr::formalism::Literal<T, F>, V>
{
    auto atom() const noexcept { return member<&record_of<V>::atom>(*this); }

    auto polarity() const noexcept { return member<&record_of<V>::polarity>(*this); }
};
}  // namespace urd

/// A literal: its atom, or (not atom).
template<tyr::TaskKind T, tyr::formalism::FactKind F>
struct fmt::formatter<tyr::formalism::LiteralView<T, F>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::formalism::LiteralView<T, F>& value, fmt::format_context& context) const;
};

#endif
