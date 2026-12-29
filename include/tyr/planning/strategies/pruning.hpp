// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STRATEGIES_PRUNING_HPP_
#define TYR_PLANNING_STRATEGIES_PRUNING_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/unextended_state_view.hpp"

#include <memory>
#include <urd/elements/index.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
class PruningStrategy
{
public:
    PruningStrategy() = default;
    virtual ~PruningStrategy() = default;

    static PruningStrategyPtr<Kind> create();

    /// A worker for parallel search: an independently usable one, or nullptr where the strategy runs sequentially only (a
    /// parallel search then fails). Each returned worker is called serially, without OS-thread
    /// affinity. State views retain the repository wrappers that produced them; these wrappers may differ in hash-distributed mode and need not identify the
    /// logical owner in shared mode. A strategy must not re-enter the search or wait for work from the same logical worker.
    [[nodiscard]] virtual PruningStrategyPtr<Kind> make_worker(urd::index<Worker>) const = 0;

    virtual bool should_prune_state(const UnextendedStateBuilderView<Kind>&) { return false; }

    /// Whether to prune `succ_state`, `delta` its changes from its parent's: whether its parent is the start state, and
    /// whether it is new. It is called at the worker that owns `succ_state`, which need not hold the parent.
    virtual bool
    should_prune_successor_state(const UnextendedStateBuilderView<Kind>& /*succ_state*/, const StateDelta& /*delta*/, bool /*parent_is_start*/, bool /*is_new*/)
    { return false; }

protected:
    PruningStrategy(const PruningStrategy&) = default;
    PruningStrategy& operator=(const PruningStrategy&) = default;
    PruningStrategy(PruningStrategy&&) = default;
    PruningStrategy& operator=(PruningStrategy&&) = default;
};

namespace detail
{

template<TaskKind Kind>
class NoPruningStrategy final : public PruningStrategy<Kind>
{
public:
    [[nodiscard]] PruningStrategyPtr<Kind> make_worker(urd::index<Worker>) const override { return PruningStrategy<Kind>::create(); }
};

}

template<TaskKind Kind>
PruningStrategyPtr<Kind> PruningStrategy<Kind>::create()
{ return std::make_shared<detail::NoPruningStrategy<Kind>>(); }
}

#endif
