// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_NODE_VIEW_HPP_
#define TYR_PLANNING_NODES_NODE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_builder.hpp"
#include "tyr/planning/nodes/node_data.hpp"
#include "tyr/planning/states/state_view.hpp"

#include <concepts>
#include <type_traits>
#include <urd/elements/view.hpp>

/// A search node: its state (a packed node reads it as its StateView; a node's builder as its state builder's view)
/// and its metric. A holder reads it as the view of its form (a stored node's index_view, a builder's view).
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::Node<Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto state() const noexcept { return self().template member<&urd::record_of<V>::state>(); }

    [[nodiscard]] auto metric() const noexcept { return self().template member<&urd::record_of<V>::metric>(); }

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
        if constexpr (urd::Builder<urd::record_of<V>>)
            return urd::Functions<urd::function<"pack", &view_mixin::pack>, urd::function<"unpack", &view_mixin::unpack>> {};
        else
            return urd::Functions<urd::function<"unpack", &view_mixin::unpack>> {};
    }
};

#endif
