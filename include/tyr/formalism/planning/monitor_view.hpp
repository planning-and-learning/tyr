// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_MONITOR_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_MONITOR_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/monitor_data.hpp"

#include <urd/elements/view.hpp>

namespace urd
{
template<::tyr::TaskKind T, typename V>
struct view_mixin<::tyr::formalism::Monitor<T>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto width() const noexcept { return self().template member<&urd::record_of<V>::width>(); }

    auto universal() const noexcept { return self().template member<&urd::record_of<V>::universal>(); }

    auto preference() const noexcept { return self().template member<&urd::record_of<V>::preference>(); }

    auto depth() const noexcept { return self().template member<&urd::record_of<V>::depth>(); }

    auto multiplicity() const noexcept { return self().template member<&urd::record_of<V>::multiplicity>(); }

    auto formula() const noexcept { return self().template member<&urd::record_of<V>::formula>(); }
};
}  // namespace urd

#endif
