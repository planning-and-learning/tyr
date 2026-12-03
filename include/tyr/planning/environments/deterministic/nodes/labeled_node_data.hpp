// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_LABELED_NODE_DATA_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_LABELED_NODE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_data.hpp"
#include "tyr/planning/successors/transition_data.hpp"

#include <type_traits>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace urd
{
/// A search node and the transition that reached it (its label), packed: its label and its node stored in the state
/// repository (their indices). Stored there too, each once (its index).
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::LabeledNode<Kind>>
{
    urd::key<::tyr::planning::LabeledNode<Kind>> index;
    urd::index<::tyr::planning::TransitionVariant> label;
    urd::index<::tyr::planning::Node<Kind>> node;

    data() = default;

    data(urd::index<::tyr::planning::TransitionVariant> label_, urd::index<::tyr::planning::Node<Kind>> node_) : index(), label(label_), node(node_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"label", &data::label>, urd::field<"node", &data::node>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::LabeledNode<Kind>> key() const noexcept { return index; }
};
}

#endif
