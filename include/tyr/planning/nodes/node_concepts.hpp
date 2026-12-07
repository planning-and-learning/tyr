// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_NODES_NODE_CONCEPTS_HPP_
#define TYR_PLANNING_NODES_NODE_CONCEPTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/pack.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// A list of nodes (builders only: built, or kept by their states' keys).
template<TaskKind Kind>
using NodeList = urd::Store<urd::sequence<NodeBuilder<Kind>>>;

}

#endif
