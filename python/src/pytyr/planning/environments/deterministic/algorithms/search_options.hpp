// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_OPTIONS_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_OPTIONS_HPP_

#include "pytyr/options.hpp"
#include "pytyr/planning/planning.hpp"

namespace tyr
{

/// A start node, given as a node of any form: kept by its state's key (keyed_node) through its repository.
template<TaskKind Kind>
struct OptionArgument<std::optional<planning::OwnedUnextendedNodeBuilderView<Kind>>>
{
    using type = std::optional<planning::NodeForm<Kind>>;
    static constexpr bool refers = true;

    static void assign(std::optional<planning::OwnedUnextendedNodeBuilderView<Kind>>& option, const type& node)
    {
        if (node.has_value())
            option.emplace(planning::keyed_node<Kind>(*node), &node->context());
        else
            option.reset();
    }
};

}  // namespace tyr

#endif
