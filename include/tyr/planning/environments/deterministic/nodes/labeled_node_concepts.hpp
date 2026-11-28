/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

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
