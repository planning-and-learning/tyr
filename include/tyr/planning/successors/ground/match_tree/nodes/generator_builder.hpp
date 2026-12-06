// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_GENERATOR_BUILDER_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_GENERATOR_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of ElementGeneratorNode: its record's members, each the counterpart of its record's.
template<typename Tag, typename C>
struct builder<::tyr::planning::match_tree::ElementGeneratorNode<Tag>, C>
{
    urd::key<::tyr::planning::match_tree::ElementGeneratorNode<Tag>> index;
    urd::Store<urd::sequence<urd::child<Tag, ::tyr::formalism::Repository>>> elements;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"elements", &builder::elements>> {}; }
};

}  // namespace urd

#endif
