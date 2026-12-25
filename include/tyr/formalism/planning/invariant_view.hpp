// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INVARIANT_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_INVARIANT_VIEW_HPP_

#include "tyr/formalism/declarations.hpp"

#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::Invariant, V>
{
    auto num_rigid_variables() const noexcept { return member<&record_of<V>::num_rigid_variables>(*this); }

    auto num_counted_variables() const noexcept { return member<&record_of<V>::num_counted_variables>(*this); }

    auto atoms() const noexcept { return member<&record_of<V>::atoms>(*this); }
};
}  // namespace urd

#endif
