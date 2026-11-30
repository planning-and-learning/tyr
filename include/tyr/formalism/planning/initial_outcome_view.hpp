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
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto choice() const noexcept { return self().template member<&urd::record_of<V>::choice>(); }

    auto probability() const noexcept { return self().template member<&urd::record_of<V>::probability>(); }

    auto literals() const noexcept { return self().template member<&urd::record_of<V>::literals>(); }

    auto fterm_values() const noexcept { return self().template member<&urd::record_of<V>::fterm_values>(); }
};
}  // namespace urd

#endif
