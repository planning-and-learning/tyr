// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_VARIABLE_BUILDER_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_VARIABLE_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_variable_builder.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of VariableSelectorNode: its record's members, each in its built form (urd::built_t).
template<typename Tag, typename C>
struct builder<::tyr::planning::match_tree::VariableSelectorNode<Tag>, C>
{
    urd::key<::tyr::planning::match_tree::VariableSelectorNode<Tag>> index;
    urd::built_t<urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>>, ::tyr::formalism::Repository> variable;
    urd::built_t<urd::flat_vector<urd::flat_optional<::tyr::planning::match_tree::Node<Tag>>>, C> domain_children;
    urd::built_t<urd::flat_optional<::tyr::planning::match_tree::Node<Tag>>, C> dontcare_child;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variable", &builder::variable>,
                           urd::field<"domain_children", &builder::domain_children>,
                           urd::field<"dontcare_child", &builder::dontcare_child>> {};
    }
};

}  // namespace urd

#endif
