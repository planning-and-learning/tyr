// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HEURISTICS_HEURISTIC_HPP_
#define TYR_PLANNING_HEURISTICS_HEURISTIC_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"

#include <cstddef>
#include <fmt/format.h>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::planning
{

/**
 * A heuristic instance is a mutable evaluator owned by one search worker. Evaluation may reuse scratch storage, update statistics, and replace the
 * relaxed plan, so evaluate() is intentionally non-const and must not be called concurrently on the same instance. The relaxed plan describes the latest
 * evaluation and must not be retained across another evaluation or reconfiguration.
 *
 * Evaluation consumes state contents through a builder and must not depend on repository registration or state identity, except where evaluate_from()
 * makes it depend on the path.
 *
 * Heavy built-in heuristics hide a task-derived definition and a worker-local evaluator behind their private implementation. Definitions are frozen before
 * being shared between workers, while evaluators own all mutable workspaces. This avoids repeating task translation without exposing those implementation
 * details through the search API. set_goal() is configuration and must run before workers are materialized, or after they have been discarded. Custom
 * heuristics need not use the same internal representation, but must return an independently mutable evaluator from make_worker() that gives equivalent
 * results for identical task, goal, and state contents. Each worker instance is called serially by its source worker. In parallel eager search, the state
 * being evaluated may be registered with a different logical owner. Evaluation must not re-enter the search or wait for work from the source worker.
 */
template<TaskKind Kind, typename V>
class Heuristic
{
    static_assert(StateBuilderViewConcept<V, Kind>, "Heuristic: V is a view of a state of Kind (StateBuilderViewConcept).");

public:
    Heuristic() = default;
    virtual ~Heuristic() = default;

    /// The task it was made for, or nullptr if it evaluates the states of any. A search of another task refuses it.
    [[nodiscard]] virtual const Task<Kind>* task() const noexcept { return nullptr; }

    virtual void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) = 0;

    virtual ygg::float_t evaluate(const V& state) = 0;

    /// As evaluate, for a heuristic that depends on the path to `state`, such as the landmarks reached on it: a sequential search reached `state` from
    /// `parent`, which it evaluated before. It calls evaluate for the state it starts in.
    virtual ygg::float_t evaluate_from([[maybe_unused]] const StateView<Kind>& parent, const V& state) { return evaluate(state); }

    [[nodiscard]] virtual HeuristicPtr<Kind, V> make_worker() const = 0;

    /// The relaxed plan of the last evaluation, or nullptr if this heuristic does not compute one. An empty plan (e.g. in a goal state or a dead end) is
    /// not nullptr. Searches decide which actions to prefer from it.
    [[nodiscard]] virtual const urd::Set<formalism::ActionRowView>* relaxed_plan() const { return nullptr; }

    /// Writes its statistics (its formatter's): most keep none.
    virtual fmt::format_context::iterator format_statistics(fmt::format_context& ctx) const { return fmt::format_to(ctx.out(), "[Heuristic] No statistics"); }

    /// Adds the statistics of `worker`, made by make_worker of this heuristic, to its statistics.
    /// ponytail: only hFF implements it; hadd, hmax and LM-cut report worker 0's statistics in a parallel search.
    virtual void absorb_statistics([[maybe_unused]] const Heuristic& worker) {}

protected:
    Heuristic(const Heuristic&) = default;
    Heuristic& operator=(const Heuristic&) = default;
    Heuristic(Heuristic&&) = default;
    Heuristic& operator=(Heuristic&&) = default;
};

}

/// A heuristic's statistics, whichever it is.
template<::tyr::TaskKind Kind, typename V>
struct fmt::formatter<tyr::planning::Heuristic<Kind, V>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::planning::Heuristic<Kind, V>& value, fmt::format_context& ctx) const
    { return value.format_statistics(ctx); }
};

#endif
