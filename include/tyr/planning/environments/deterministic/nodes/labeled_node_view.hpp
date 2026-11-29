// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_LABELED_NODE_VIEW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_LABELED_NODE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_builder.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_data.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/view.hpp>

/// A search node and the transition that reached it: its label (a transition view) and its node.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::LabeledNode<Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto label() const noexcept { return self().template member<&urd::record_of<V>::label>(); }

    [[nodiscard]] auto node() const noexcept { return self().template member<&urd::record_of<V>::node>(); }

    /// Its record (urd::pack): its label's key and its node's key (a built node's own index: none where it is not
    /// interned). A labeled node's builder's only, its label stored (std::invalid_argument otherwise: a label of its own
    /// is stored first, StateRepository::intern).
    [[nodiscard]] urd::data<::tyr::planning::LabeledNode<Kind>> pack() const
        requires urd::Builder<urd::record_of<V>>
    { return urd::pack(self()); }

    static constexpr auto functions() noexcept
    {
        if constexpr (urd::Builder<urd::record_of<V>>)
            return urd::Functions<urd::function<"pack", &view_mixin::pack>> {};
        else
            return urd::Functions<> {};
    }
};

#endif
