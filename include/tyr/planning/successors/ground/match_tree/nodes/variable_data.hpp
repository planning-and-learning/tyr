// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_VARIABLE_DATA_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_VARIABLE_DATA_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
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
struct data<::tyr::planning::match_tree::VariableSelectorNode<Tag>>
{
    urd::key<::tyr::planning::match_tree::VariableSelectorNode<Tag>> index;
    urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>> variable;
    /// The values with a child, ascending, and the child of each: most values of a large domain have none.
    urd::Store<urd::sequence<::tyr::formalism::FDRValue>, urd::flat> values;
    urd::Store<urd::sequence<::tyr::planning::match_tree::Node<Tag>>, urd::flat> value_children;
    urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> dontcare_child;

    data() = default;

    data(urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>> variable_,
         urd::Store<urd::sequence<::tyr::formalism::FDRValue>, urd::flat> values_,
         urd::Store<urd::sequence<::tyr::planning::match_tree::Node<Tag>>, urd::flat> value_children_,
         urd::flat_optional<::tyr::planning::match_tree::Node<Tag>> dontcare_child_) :
        index(),
        variable(variable_),
        values(std::move(values_)),
        value_children(std::move(value_children_)),
        dontcare_child(std::move(dontcare_child_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    using fields = urd::Fields<urd::field<"variable", &data::variable>,
                               urd::field<"values", &data::values>,
                               urd::field<"value_children", &data::value_children>,
                               urd::field<"dontcare_child", &data::dontcare_child>>;

    [[nodiscard]] urd::key<::tyr::planning::match_tree::VariableSelectorNode<Tag>> key() const noexcept
    { return urd::key<::tyr::planning::match_tree::VariableSelectorNode<Tag>>(index); }
};
}

#endif
