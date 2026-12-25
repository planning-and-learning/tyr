// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_REQUIRE_SAME_TASK_HPP_
#define TYR_PLANNING_REQUIRE_SAME_TASK_HPP_

#include "tyr/planning/declarations.hpp"

#include <concepts>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace tyr::planning
{

/// What is made for a planning task and points to it: a service, a repository, a heuristic.
template<typename T, typename Kind>
concept MadeForTask = TaskKind<Kind> && requires(const T& object) {
    { std::to_address(object.task()) } -> std::convertible_to<const Task<Kind>*>;
};

/// Throws std::invalid_argument with `message` unless the others are made for the task of the first. Those whose task is
/// null, as a heuristic that evaluates the states of any, go with every task.
template<TaskKind Kind, MadeForTask<Kind> First, MadeForTask<Kind>... Others>
void require_same_task(std::string_view message, const First& first, const Others&... others)
{
    const Task<Kind>* const task = std::to_address(first.task());
    const auto fits = [&](const Task<Kind>* other) { return !other || other == task; };
    if (!(fits(std::to_address(others.task())) && ...))
        throw std::invalid_argument(std::string(message));
}

}

#endif
