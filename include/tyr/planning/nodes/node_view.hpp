// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_NODE_VIEW_HPP_
#define TYR_PLANNING_NODES_NODE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_builder.hpp"
#include "tyr/planning/states/state_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"

#include <concepts>
#include <stdexcept>
#include <type_traits>
#include <urd/elements/view.hpp>
#include <vector>

/// A search node (a builder only): its state (the view of the form its builder holds it in: its key's StateView, or its
/// state builder's view), its metric and accumulators, and its cost under the task's direction.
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

    /// What its plan accumulated (total-cost, total-time), which its successors continue.
    [[nodiscard]] ::tyr::planning::Accumulators accumulators() const noexcept { return ::tyr::planning::Accumulators { total_cost(), total_time() }; }

    /// Its metric as a cost to minimize: the metric under minimize, its negation under maximize.
    [[nodiscard]] ygg::float_t cost() const { return ::tyr::formalism::normalized_cost(self().context().task()->task().direction(), metric()); }

    /// The node unpacked (urd::unpacked): its builder itself, unowned.
    [[nodiscard]] ::tyr::planning::SharedNodeBuilderView<Kind> unpack() const { return urd::unpacked(self()); }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"unpack", &view_mixin::unpack>,
                              urd::function<"accumulators", &view_mixin::accumulators>,
                              urd::function<"cost", &view_mixin::cost>> {};
    }
};

#endif
