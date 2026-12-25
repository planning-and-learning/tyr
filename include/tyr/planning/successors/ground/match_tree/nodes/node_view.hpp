// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_NODE_VIEW_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_NODES_NODE_VIEW_HPP_

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/atom_data.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/constraint_data.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/generator_data.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/negative_fact_data.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/variable_data.hpp"

#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <utility>

namespace urd
{
template<typename Tag, typename V>
struct view_mixin<::tyr::planning::match_tree::AtomSelectorNode<Tag>, V>
{
    auto atom() const noexcept { return member<&record_of<V>::atom>(*this); }

    auto true_child() const noexcept { return member<&record_of<V>::true_child>(*this); }

    auto false_child() const noexcept { return member<&record_of<V>::false_child>(*this); }

    auto dontcare_child() const noexcept { return member<&record_of<V>::dontcare_child>(*this); }
};

template<typename Tag, typename V>
struct view_mixin<::tyr::planning::match_tree::NumericConstraintSelectorNode<Tag>, V>
{
    auto constraint() const noexcept { return member<&record_of<V>::constraint>(*this); }

    auto true_child() const noexcept { return member<&record_of<V>::true_child>(*this); }

    auto dontcare_child() const noexcept { return member<&record_of<V>::dontcare_child>(*this); }
};

template<typename Tag, typename V>
struct view_mixin<::tyr::planning::match_tree::ElementGeneratorNode<Tag>, V>
{
    auto elements() const noexcept { return member<&record_of<V>::elements>(*this); }
};

template<typename Tag, typename V>
struct view_mixin<::tyr::planning::match_tree::VariableSelectorNode<Tag>, V>
{
    auto variable() const noexcept { return member<&record_of<V>::variable>(*this); }

    auto values() const noexcept { return member<&record_of<V>::values>(*this); }

    auto value_children() const noexcept { return member<&record_of<V>::value_children>(*this); }

    auto dontcare_child() const noexcept { return member<&record_of<V>::dontcare_child>(*this); }
};

template<typename Tag, typename V>
struct view_mixin<::tyr::planning::match_tree::NegativeFactSelectorNode<Tag>, V>
{
    auto variable() const noexcept { return member<&record_of<V>::variable>(*this); }

    auto value() const noexcept { return member<&record_of<V>::value>(*this); }

    auto true_child() const noexcept { return member<&record_of<V>::true_child>(*this); }

    auto dontcare_child() const noexcept { return member<&record_of<V>::dontcare_child>(*this); }
};
}  // namespace urd

#endif
