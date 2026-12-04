// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_CONSTRAINT_BUILDER_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_CONSTRAINT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of NumericConstraintSelectorNode: its record's members, each the counterpart of its record's.
template<typename Tag, typename C>
struct builder<::tyr::planning::match_tree::NumericConstraintSelectorNode<Tag>, C>
{
    urd::key<::tyr::planning::match_tree::NumericConstraintSelectorNode<Tag>> index;
    urd::child<::tyr::formalism::BinaryOperator<::tyr::GroundTag, ::tyr::formalism::BooleanOperatorKind>, ::tyr::formalism::Repository>
        constraint;
    std::optional<urd::child_variant<::tyr::planning::match_tree::NodeTypes<Tag>, C>> true_child;
    std::optional<urd::child_variant<::tyr::planning::match_tree::NodeTypes<Tag>, C>> dontcare_child;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"constraint", &builder::constraint>,
                           urd::field<"true_child", &builder::true_child>,
                           urd::field<"dontcare_child", &builder::dontcare_child>> {};
    }
};

}  // namespace urd

#endif
