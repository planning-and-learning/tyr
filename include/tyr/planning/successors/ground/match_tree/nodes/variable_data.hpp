// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_VARIABLE_DATA_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_VARIABLE_DATA_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <utility>

namespace urd
{
template<typename Tag>
struct data<::tyr::planning::match_tree::VariableSelectorNode<Tag>>
{
    urd::key<::tyr::planning::match_tree::VariableSelectorNode<Tag>> index;
    urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>> variable;
    urd::Store<urd::sequence<urd::flat_optional<::tyr::planning::match_tree::Node<Tag>>>, urd::flat> domain_children;
    urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> dontcare_child;

    data() = default;

    data(urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>> variable_,
         urd::Store<urd::sequence<urd::flat_optional<::tyr::planning::match_tree::Node<Tag>>>, urd::flat> domain_children_,
         urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> dontcare_child_) :
        index(),
        variable(variable_),
        domain_children(std::move(domain_children_)),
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
        return urd::Fields<urd::field<"variable", &data::variable>,
                           urd::field<"domain_children", &data::domain_children>,
                           urd::field<"dontcare_child", &data::dontcare_child>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::match_tree::VariableSelectorNode<Tag>> key() const noexcept
    { return urd::key<::tyr::planning::match_tree::VariableSelectorNode<Tag>>(index); }
};
}

#endif
