// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_ATOM_DATA_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_ATOM_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{
template<typename Tag>
struct data<::tyr::planning::match_tree::AtomSelectorNode<Tag>>
{
    urd::key<::tyr::planning::match_tree::AtomSelectorNode<Tag>> index;
    urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>> atom;
    urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> true_child;
    urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> false_child;
    urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> dontcare_child;

    data() = default;

    data(urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>> atom_,
         urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> true_child_,
         urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> false_child_,
         urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> dontcare_child_) :
        index(),
        atom(atom_),
        true_child(std::move(true_child_)),
        false_child(std::move(false_child_)),
        dontcare_child(std::move(dontcare_child_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"atom", &data::atom>,
                           urd::field<"true_child", &data::true_child>,
                           urd::field<"false_child", &data::false_child>,
                           urd::field<"dontcare_child", &data::dontcare_child>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::match_tree::AtomSelectorNode<Tag>> key() const noexcept
    { return urd::key<::tyr::planning::match_tree::AtomSelectorNode<Tag>>(index); }
};
}

#endif
