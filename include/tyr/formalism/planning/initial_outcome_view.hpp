// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INITIAL_OUTCOME_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_INITIAL_OUTCOME_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/initial_outcome_data.hpp"

#include <urd/elements/view.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::InitialOutcome, V>
{
    auto choice() const noexcept { return member<&record_of<V>::choice>(*this); }

    auto probability() const noexcept { return member<&record_of<V>::probability>(*this); }

    auto literals() const noexcept { return member<&record_of<V>::literals>(*this); }

    auto fterm_values() const noexcept { return member<&record_of<V>::fterm_values>(*this); }
};
}  // namespace urd

#endif
