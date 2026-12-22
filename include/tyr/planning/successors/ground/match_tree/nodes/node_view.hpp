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
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto atom() const noexcept { return self().template member<&urd::record_of<V>::atom>(); }

    auto true_child() const noexcept { return self().template member<&urd::record_of<V>::true_child>(); }

    auto false_child() const noexcept { return self().template member<&urd::record_of<V>::false_child>(); }

    auto dontcare_child() const noexcept { return self().template member<&urd::record_of<V>::dontcare_child>(); }
};

template<typename Tag, typename V>
struct view_mixin<::tyr::planning::match_tree::NumericConstraintSelectorNode<Tag>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto constraint() const noexcept { return self().template member<&urd::record_of<V>::constraint>(); }

    auto true_child() const noexcept { return self().template member<&urd::record_of<V>::true_child>(); }

    auto dontcare_child() const noexcept { return self().template member<&urd::record_of<V>::dontcare_child>(); }
};

template<typename Tag, typename V>
struct view_mixin<::tyr::planning::match_tree::ElementGeneratorNode<Tag>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto elements() const noexcept { return self().template member<&urd::record_of<V>::elements>(); }
};

template<typename Tag, typename V>
struct view_mixin<::tyr::planning::match_tree::VariableSelectorNode<Tag>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto variable() const noexcept { return self().template member<&urd::record_of<V>::variable>(); }

    auto values() const noexcept { return self().template member<&urd::record_of<V>::values>(); }

    auto value_children() const noexcept { return self().template member<&urd::record_of<V>::value_children>(); }

    auto dontcare_child() const noexcept { return self().template member<&urd::record_of<V>::dontcare_child>(); }
};

template<typename Tag, typename V>
struct view_mixin<::tyr::planning::match_tree::NegativeFactSelectorNode<Tag>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto variable() const noexcept { return self().template member<&urd::record_of<V>::variable>(); }

    auto value() const noexcept { return self().template member<&urd::record_of<V>::value>(); }

    auto true_child() const noexcept { return self().template member<&urd::record_of<V>::true_child>(); }

    auto dontcare_child() const noexcept { return self().template member<&urd::record_of<V>::dontcare_child>(); }
};
}  // namespace urd

#endif
