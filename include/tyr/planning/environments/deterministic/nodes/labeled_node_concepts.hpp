// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_LABELED_NODE_CONCEPTS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_LABELED_NODE_CONCEPTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_builder.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_data.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/data.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// Lists of labeled nodes: being built or held (their builders) and packed (their records).
template<TaskKind Kind>
using LabeledNodeList = urd::Store<urd::sequence<urd::builder<LabeledNode<Kind>, StateRepository<Kind>>>>;

template<TaskKind Kind>
using LabeledNodeRecordList = urd::Store<urd::sequence<urd::data<LabeledNode<Kind>>>>;

}

#endif
