// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_VIEW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLAN_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_builder.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_data.hpp"
#include "tyr/planning/nodes/node_view.hpp"

#include <cstddef>
#include <fmt/base.h>
#include <ranges>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

/// A plan: its start node and the labeled nodes that follow it; its length, the node it ends in, the metric's value there
/// (at its schedule where it depends on durations not fixed yet), its total-cost, its direction, and its cost (the metric
/// under minimize, negated under maximize).
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto start_node() const noexcept { return self().template member<&urd::record_of<V>::start_node>(); }

    [[nodiscard]] auto labeled_succ_nodes() const noexcept { return self().template member<&urd::record_of<V>::labeled_succ_nodes>(); }

    [[nodiscard]] std::size_t length() const noexcept { return std::ranges::size(labeled_succ_nodes()); }

    /// Of a temporal plan, its schedule (schedule_plan): each step's happening's time, and each step's duration (a
    /// start's: its action's duration; NaN for the others). Empty for a plan of a task without durative actions.
    [[nodiscard]] auto times() const noexcept { return self().template member<&urd::record_of<V>::times>(); }

    [[nodiscard]] auto durations() const noexcept { return self().template member<&urd::record_of<V>::durations>(); }

    [[nodiscard]] bool empty() const noexcept { return length() == 0; }

    /// The node it ends in: its last labeled node's, or its start node.
    [[nodiscard]] auto goal_node() const noexcept
    {
        const auto steps = labeled_succ_nodes();
        return std::ranges::empty(steps) ? start_node() : (*std::ranges::prev(std::ranges::end(steps))).node();
    }

    /// The metric's value at the node it ends in (its start node's where it has no step); where that depends on
    /// durations not fixed yet, at its schedule (schedule_optimal: whether the schedule minimizes it).
    [[nodiscard]] ygg::float_t metric() const
    {
        const auto goal = goal_node();
        return goal.metric_fixed() ? goal.metric() : self().template member<&urd::record_of<V>::schedule_metric>();
    }

    /// The total-cost it accumulates; where that depends on durations not fixed yet, at its schedule.
    [[nodiscard]] ygg::float_t total_cost() const
    {
        const auto total = goal_node().total_cost_expression().number();
        return total.has_value() ? *total : self().template member<&urd::record_of<V>::schedule_total_cost>();
    }

    /// Whether its schedule minimizes its metric (direction-normalized), as the solver proved it: true where its metric
    /// is a number in the node it ends in; false where the solver could not decide the optimum (nonlinear, or not
    /// attained), its schedule then one meeting the plan.
    [[nodiscard]] bool schedule_optimal() const { return self().template member<&urd::record_of<V>::schedule_optimal>(); }

    /// The direction the task's metric is optimized in (minimize where the task has none).
    [[nodiscard]] ::tyr::formalism::OptimizationDirection direction() const { return goal_node().direction(); }

    /// Its cost to minimize: its metric under minimize, its negation under maximize; 0 where it has no step.
    [[nodiscard]] ygg::float_t cost() const { return empty() ? ygg::float_t { 0 } : ::tyr::planning::normalized_cost(direction(), metric()); }

    /// Its record (urd::pack): its nodes' keys (a built node's own index: none where it is not interned). A plan's
    /// builder's only.
    [[nodiscard]] urd::data<::tyr::planning::Plan<::tyr::planning::DeterministicTag, Kind>> pack() const
        requires urd::Builder<urd::record_of<V>>
    { return urd::pack(self()); }

    static constexpr auto functions() noexcept
    {
        constexpr auto read = urd::Functions<urd::function<"length", &view_mixin::length>,
                                             urd::function<"empty", &view_mixin::empty>,
                                             urd::function<"goal_node", &view_mixin::goal_node>,
                                             urd::function<"times", &view_mixin::times>,
                                             urd::function<"durations", &view_mixin::durations>,
                                             urd::function<"metric", &view_mixin::metric>,
                                             urd::function<"total_cost", &view_mixin::total_cost>,
                                             urd::function<"schedule_optimal", &view_mixin::schedule_optimal>,
                                             urd::function<"direction", &view_mixin::direction>,
                                             urd::function<"cost", &view_mixin::cost>> {};
        if constexpr (urd::Builder<urd::record_of<V>>)
            return urd::Functions<urd::function<"pack", &view_mixin::pack>> {} + read;
        else
            return read;
    }
};

/// A plan, as its views (borrowed or owned, of its builder or its record; a stored plan's) write it: its actions, one per
/// line.
template<::tyr::TaskKind Kind, typename R>
struct fmt::formatter<urd::borrowed_view<tyr::planning::Plan<tyr::planning::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, R>, char> :
    ygg::without_format_spec
{
    fmt::format_context::iterator
    format(const urd::borrowed_view<tyr::planning::Plan<tyr::planning::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, R>& value,
           fmt::format_context& ctx) const;
};

template<::tyr::TaskKind Kind, typename R>
struct fmt::formatter<urd::owning_view<tyr::planning::Plan<tyr::planning::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, R>, char> :
    fmt::formatter<urd::borrowed_view<tyr::planning::Plan<tyr::planning::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, R>, char>
{
};

template<::tyr::TaskKind Kind, typename K>
struct fmt::formatter<urd::index_view<tyr::planning::Plan<tyr::planning::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, K>, char> :
    ygg::without_format_spec
{
    fmt::format_context::iterator
    format(const urd::index_view<tyr::planning::Plan<tyr::planning::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, K>& value,
           fmt::format_context& ctx) const;
};

#endif
