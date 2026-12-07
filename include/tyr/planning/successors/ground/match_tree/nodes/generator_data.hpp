// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_GENERATOR_DATA_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_GENERATOR_DATA_HPP_

#include "tyr/planning/successors/ground/match_tree/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace urd
{
template<typename Tag>
struct data<::tyr::planning::match_tree::ElementGeneratorNode<Tag>>
{
    urd::key<::tyr::planning::match_tree::ElementGeneratorNode<Tag>> index;
    urd::Store<urd::sequence<urd::index<Tag>>, urd::flat> elements;

    data() = default;

    data(urd::Store<urd::sequence<urd::index<Tag>>, urd::flat> elements_) : index(), elements(std::move(elements_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"elements", &data::elements>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::match_tree::ElementGeneratorNode<Tag>> key() const noexcept
    { return urd::key<::tyr::planning::match_tree::ElementGeneratorNode<Tag>>(index); }
};
}

#endif
