// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TEMPORAL_PART_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_TEMPORAL_PART_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/temporal_part_data.hpp"

#include <urd/elements/view.hpp>

namespace urd
{
template<::tyr::TaskKind T, typename V>
struct view_mixin<::tyr::formalism::TemporalPart<T>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto min_durations() const noexcept { return self().template member<&urd::record_of<V>::min_durations>(); }

    auto strict_min_durations() const noexcept { return self().template member<&urd::record_of<V>::strict_min_durations>(); }

    auto max_durations() const noexcept { return self().template member<&urd::record_of<V>::max_durations>(); }

    auto strict_max_durations() const noexcept { return self().template member<&urd::record_of<V>::strict_max_durations>(); }

    auto end_min_durations() const noexcept { return self().template member<&urd::record_of<V>::end_min_durations>(); }

    auto end_strict_min_durations() const noexcept { return self().template member<&urd::record_of<V>::end_strict_min_durations>(); }

    auto end_max_durations() const noexcept { return self().template member<&urd::record_of<V>::end_max_durations>(); }

    auto end_strict_max_durations() const noexcept { return self().template member<&urd::record_of<V>::end_strict_max_durations>(); }

    auto over_all() const noexcept { return self().template member<&urd::record_of<V>::over_all>(); }

    auto end_condition() const noexcept { return self().template member<&urd::record_of<V>::end_condition>(); }

    auto end_effects() const noexcept { return self().template member<&urd::record_of<V>::end_effects>(); }

    auto end_choices() const noexcept { return self().template member<&urd::record_of<V>::end_choices>(); }
};
}  // namespace urd

#endif
