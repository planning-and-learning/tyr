// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_VARIABLE_BUILDER_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_VARIABLE_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/formalism/planning/fdr_variable_builder.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of VariableSelectorNode: its record's members, each the counterpart of its record's.
template<typename Tag, typename C>
struct builder<::tyr::planning::match_tree::VariableSelectorNode<Tag>, C>
{
    urd::key<::tyr::planning::match_tree::VariableSelectorNode<Tag>> index;
    urd::child<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>, ::tyr::formalism::Repository> variable;
    urd::Store<urd::sequence<::tyr::formalism::FDRValue>> values;
    urd::Store<urd::sequence<urd::child_variant<::tyr::planning::match_tree::NodeTypes<Tag>, C>>> value_children;
    std::optional<urd::child_variant<::tyr::planning::match_tree::NodeTypes<Tag>, C>> dontcare_child;

    using fields = urd::Fields<urd::field<"variable", &builder::variable>,
                               urd::field<"values", &builder::values>,
                               urd::field<"value_children", &builder::value_children>,
                               urd::field<"dontcare_child", &builder::dontcare_child>>;
};

}  // namespace urd

#endif
