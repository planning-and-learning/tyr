// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_SUCCESSORS_CHECK_REPOSITORY_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_SUCCESSORS_CHECK_REPOSITORY_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"

#include <stdexcept>

namespace tyr::planning
{

/// Throws unless `node` reads through `repository`: a successor's states are builders of its node's repository.
template<TaskKind Kind>
void check_repository(const StateRepository<Kind>& repository, const UnextendedNodeBuilderView<Kind>& node)
{
    if (&node.context() != &repository)
        throw std::invalid_argument("successors: the node belongs to a different state repository.");
}

}

#endif
