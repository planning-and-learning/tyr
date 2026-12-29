// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_EXTENDED_NODE_VIEW_HPP_
#define TYR_PLANNING_NODES_EXTENDED_NODE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/extended_node_builder.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/extended_state_view.hpp"

#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>

/// An extended node: what a node reads (NodeReads), its state extended.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::ExtendedNode<Kind>, V> : ::tyr::planning::NodeReads<V>
{
private:
    using Reads = ::tyr::planning::NodeReads<V>;

    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    /// The node it extends.
    [[nodiscard]] const ::tyr::planning::SharedUnextendedNodeBuilderView<Kind>& unextended() const noexcept { return *urd::record(self()).unextended; }

    [[nodiscard]] ::tyr::planning::ExtendedStateBuilderView<Kind> state() const noexcept { return *urd::record(self()).state; }

    [[nodiscard]] ygg::float_t metric() const noexcept { return unextended().metric(); }

    [[nodiscard]] ygg::float_t total_cost() const noexcept { return unextended().total_cost(); }

    [[nodiscard]] ygg::float_t total_time() const noexcept { return unextended().total_time(); }

    static constexpr auto functions() noexcept
    {
        return Reads::functions()
               + urd::Functions<urd::function<"unextended", &view_mixin::unextended>,
                                urd::function<"state", &view_mixin::state>,
                                urd::function<"metric", &view_mixin::metric>,
                                urd::function<"total_cost", &view_mixin::total_cost>,
                                urd::function<"total_time", &view_mixin::total_time>> {};
    }
};

#endif
