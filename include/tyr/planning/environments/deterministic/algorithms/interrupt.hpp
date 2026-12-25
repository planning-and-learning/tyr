// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_INTERRUPT_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_INTERRUPT_HPP_

#include <chrono>

namespace tyr::planning
{

/// Sets the function through which the running program interrupts a search (none by default): a search calls it in the thread
/// it was called from, at most every interrupt_interval; an exception it throws ends the search as any other does. Signals
/// are the process's, and so is this function: pytyr's raises KeyboardInterrupt on Ctrl-C.
void set_interrupt_check(void (*check)());

inline constexpr auto interrupt_interval = std::chrono::milliseconds(100);

/// Calls the function set, unless this thread did within the last interrupt_interval.
void check_interrupt();

}

#endif
