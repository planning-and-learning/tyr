// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/interrupt.hpp"

#include <atomic>
#include <chrono>

namespace tyr::planning
{
namespace
{
std::atomic<void (*)()> g_interrupt_check = nullptr;
}

void set_interrupt_check(void (*check)()) { g_interrupt_check = check; }

void check_interrupt()
{
    const auto check = g_interrupt_check.load(std::memory_order_relaxed);
    if (!check)
        return;
    thread_local auto next = std::chrono::steady_clock::time_point {};
    const auto now = std::chrono::steady_clock::now();
    if (now < next)
        return;
    next = now + interrupt_interval;
    check();
}

}
