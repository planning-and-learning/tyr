// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_VIEW_HPP_
#define TYR_PLANNING_SUCCESSORS_SCHEDULE_RECORDER_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/schedule_recorder_data.hpp"

#include <urd/elements/view.hpp>

/// A plan's recording read (a builder's): its timeline, its frontier's global timepoints, whether it is consistent.
template<typename V>
struct urd::view_mixin<::tyr::planning::ScheduleRecorder, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) timeline() const noexcept { return self().template member<&urd::record_of<V>::timeline>(); }
    [[nodiscard]] decltype(auto) global() const noexcept { return self().template member<&urd::record_of<V>::global>(); }
    [[nodiscard]] decltype(auto) consistent() const noexcept { return self().template member<&urd::record_of<V>::consistent>(); }
};

#endif
