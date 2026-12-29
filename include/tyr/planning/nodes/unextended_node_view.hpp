// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_UNEXTENDED_NODE_VIEW_HPP_
#define TYR_PLANNING_NODES_UNEXTENDED_NODE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/unextended_node_builder.hpp"
#include "tyr/planning/states/unextended_state_view.hpp"

#include <concepts>
#include <stdexcept>
#include <type_traits>
#include <urd/elements/view.hpp>
#include <vector>

namespace tyr::planning
{

/// What the view V of a node, extended or not, reads by its metric(), total_cost() and total_time().
template<typename V>
struct NodeReads
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    /// What its plan accumulated (total-cost, total-time), which its successors continue.
    [[nodiscard]] Accumulators accumulators() const noexcept { return Accumulators { self().total_cost(), self().total_time() }; }

    /// Its metric as a cost to minimize: the metric under minimize, its negation under maximize.
    [[nodiscard]] ygg::float_t cost() const { return formalism::normalized_cost(self().context().task()->task().direction(), self().metric()); }

    static constexpr auto functions() noexcept
    { return urd::Functions<urd::function<"accumulators", &NodeReads::accumulators>, urd::function<"cost", &NodeReads::cost>> {}; }
};

}

/// A search node (a builder only): its state (the view of the form its builder holds it in: its key's UnextendedStateView, or its
/// state builder's view), its metric and accumulators, and its cost under the task's direction.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::UnextendedNode<Kind>, V> : ::tyr::planning::NodeReads<V>
{
private:
    using Reads = ::tyr::planning::NodeReads<V>;

    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto state() const noexcept { return member<&record_of<V>::state>(*this); }

    [[nodiscard]] auto metric() const noexcept { return member<&record_of<V>::metric>(*this); }

    [[nodiscard]] auto total_cost() const noexcept { return member<&record_of<V>::total_cost>(*this); }

    [[nodiscard]] auto total_time() const noexcept { return member<&record_of<V>::total_time>(*this); }

    /// The node unpacked (urd::unpacked): its builder itself, unowned.
    [[nodiscard]] ::tyr::planning::SharedUnextendedNodeBuilderView<Kind> unpack() const { return urd::unpacked(self()); }

    static constexpr auto functions() noexcept { return Reads::functions() + urd::Functions<urd::function<"unpack", &view_mixin::unpack>> {}; }
};

#endif
