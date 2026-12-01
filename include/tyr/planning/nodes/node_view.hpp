// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_NODE_VIEW_HPP_
#define TYR_PLANNING_NODES_NODE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_builder.hpp"
#include "tyr/planning/nodes/node_data.hpp"
#include "tyr/planning/states/state_view.hpp"
#include "tyr/planning/states/symbolic_expression.hpp"
#include "tyr/formalism/planning/metric_view.hpp"

#include <concepts>
#include <stdexcept>
#include <type_traits>
#include <urd/elements/view.hpp>
#include <vector>

namespace tyr::planning
{
/// The metric's value in `state` reached with `accumulators`, as an expression over its durations (a number where it
/// reads no value that depends on a duration not fixed yet).
template<TaskKind Kind>
SymbolicExpression metric_expression(const StateBuilderView<Kind>& state, const Accumulators& accumulators, const MonitorProgram<Kind>& monitors);

/// The total-cost of the plan reaching `state` with `accumulators`: its accumulator's and the part its state holds that
/// depends on durations not fixed yet, as an expression over its durations.
template<TaskKind Kind>
SymbolicExpression total_cost_expression(const StateBuilderView<Kind>& state, const Accumulators& accumulators);

/// The violations of each of the task's preferences (by position: Task.task().preferences()) if the plan ends in `state`
/// (closed under the axioms), reached with `accumulators`, its formulas over the state trajectory stepped by `monitors`:
/// what (is-violated name) reads (PDDL 3).
template<TaskKind Kind>
std::vector<ygg::float_t> preference_violations(const StateBuilderView<Kind>& state, const Accumulators& accumulators, const MonitorProgram<Kind>& monitors);
}

/// A search node: its state (a packed node reads it as its StateView; a node's builder as its state builder's view),
/// its metric and accumulators, its cost under the task's direction, and, where they depend on durations not
/// fixed yet, its metric and total-cost as expressions over its state's durations. A holder reads it as the view of its
/// form (a stored node's index_view, a builder's view).
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::Node<Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto state() const noexcept { return self().template member<&urd::record_of<V>::state>(); }

    [[nodiscard]] auto metric() const noexcept { return self().template member<&urd::record_of<V>::metric>(); }

    [[nodiscard]] auto total_cost() const noexcept { return self().template member<&urd::record_of<V>::total_cost>(); }

    [[nodiscard]] auto total_time() const noexcept { return self().template member<&urd::record_of<V>::total_time>(); }

    /// Whether its metric is a number (false where it depends on a duration not fixed yet or reads is-violated, the plan's
    /// violations, decided where it ends: metric_expression gives it).
    [[nodiscard]] auto metric_fixed() const noexcept { return self().template member<&urd::record_of<V>::metric_fixed>(); }

    /// Its metric as an expression over its state's durations (a number where metric_fixed).
    [[nodiscard]] ::tyr::planning::SymbolicExpression metric_expression(const ::tyr::planning::MonitorProgram<Kind>& monitors) const
    {
        const auto state = self().state().unpack();
        return ::tyr::planning::metric_expression<Kind>(state, accumulators(), monitors);
    }

    /// Its total-cost as an expression over its state's durations: its accumulator's (total_cost) and the part that
    /// depends on durations not fixed yet.
    [[nodiscard]] ::tyr::planning::SymbolicExpression total_cost_expression() const
    {
        const auto state = self().state().unpack();
        return ::tyr::planning::total_cost_expression<Kind>(state, accumulators());
    }

    /// The violations of each of the task's preferences if its plan ends at it (PDDL 3: what is-violated reads), by
    /// preference; its state's monitors hold its formulas over the state trajectory, `monitors` steps them.
    [[nodiscard]] std::vector<ygg::float_t> preference_violations(const ::tyr::planning::MonitorProgram<Kind>& monitors) const
    {
        const auto state = self().state().unpack();
        return ::tyr::planning::preference_violations<Kind>(state, accumulators(), monitors);
    }

    /// What its plan accumulated (total-cost, total-time), which its successors continue.
    [[nodiscard]] ::tyr::planning::Accumulators accumulators() const noexcept { return ::tyr::planning::Accumulators { total_cost(), total_time() }; }

    /// Its metric as a cost to minimize: the metric under minimize, its negation under maximize. std::domain_error where
    /// the metric is not fixed (metric_fixed; metric_expression gives it).
    [[nodiscard]] ygg::float_t cost() const
    {
        if (!metric_fixed())
            throw std::domain_error("Node::cost(): the metric depends on durations not fixed yet or reads is-violated (metric_expression gives it).");
        return ::tyr::formalism::normalized_cost(self().context().task()->task().direction(), metric());
    }

    /// Its record (urd::pack): its state's key (a registered state's index; none for a state being built), its metric,
    /// and its own index (none where the builder is not interned). A node's builder's only (a packed node is its record).
    [[nodiscard]] urd::data<::tyr::planning::Node<Kind>> pack() const
        requires urd::Builder<urd::record_of<V>>
    { return urd::pack(self()); }

    /// The node unpacked (urd::unpacked), on every form: a builder's view the builder itself, unowned; a stored node and a
    /// record held outside its repository as the repository unpacks them (StateRepository::unpack: the state unpacked).
    [[nodiscard]] ::tyr::planning::SharedNodeBuilderView<Kind> unpack() const { return urd::unpacked(self()); }

    static constexpr auto functions() noexcept
    {
        constexpr auto read = urd::Functions<urd::function<"unpack", &view_mixin::unpack>,
                                             urd::function<"accumulators", &view_mixin::accumulators>,
                                             urd::function<"cost", &view_mixin::cost>,
                                             urd::function<"metric_expression", &view_mixin::metric_expression, urd::arg<"monitors">>,
                                             urd::function<"total_cost_expression", &view_mixin::total_cost_expression>,
                                             urd::function<"preference_violations", &view_mixin::preference_violations, urd::arg<"monitors">>> {};
        if constexpr (urd::Builder<urd::record_of<V>>)
            return urd::Functions<urd::function<"pack", &view_mixin::pack>> {} + read;
        else
            return read;
    }
};

#endif
