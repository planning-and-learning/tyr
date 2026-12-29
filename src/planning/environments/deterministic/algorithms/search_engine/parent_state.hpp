// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PARENT_STATE_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PARENT_STATE_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"
#include "tyr/planning/states/worker_state_index.hpp"

#include <urd/elements/index.hpp>

namespace tyr::planning::detail
{

template<TaskKind Kind, SearchKind Search>
struct ParentStatePolicy;

template<TaskKind Kind>
struct ParentStatePolicy<Kind, SequentialSearch>
{
    using Type = urd::index<UnextendedState<Kind>>;

    static constexpr Type no_parent() noexcept { return Type(); }

    static constexpr Type make_parent(WorkerStateIndex<Kind> parent) noexcept { return parent.state; }

    static ygg::float_t evaluate(Heuristic<Kind>& heuristic, Type parent, const ExtendedStateBuilderView<Kind>& state)
    { return parent.is_none() ? heuristic.evaluate(state) : heuristic.evaluate_from(urd::resolve(parent, state.context()), state); }
};

template<TaskKind Kind>
struct ParentStatePolicy<Kind, ParallelSearch>
{
    using Type = WorkerStateIndex<Kind>;

    static constexpr Type no_parent() noexcept { return Type { urd::index<Worker>(), urd::index<UnextendedState<Kind>>() }; }

    static constexpr Type make_parent(WorkerStateIndex<Kind> parent) noexcept { return parent; }

    static ygg::float_t evaluate(Heuristic<Kind>& heuristic, Type /*parent*/, const ExtendedStateBuilderView<Kind>& state) { return heuristic.evaluate(state); }
};

}

#endif
