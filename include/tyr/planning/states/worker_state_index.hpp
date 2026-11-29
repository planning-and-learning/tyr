// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_WORKER_STATE_INDEX_HPP_
#define TYR_PLANNING_STATES_WORKER_STATE_INDEX_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
struct WorkerStateIndex
{
    urd::index<Worker> worker;
    urd::index<State<Kind>> state;

    [[nodiscard]] bool is_max() const noexcept { return worker.is_none() && state.is_none(); }

    static constexpr auto identifying_members() noexcept { return urd::Members<&WorkerStateIndex::worker, &WorkerStateIndex::state> {}; }
};

}

#endif
