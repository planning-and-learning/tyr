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

#include "tyr/planning/environments/deterministic/nodes/nodes.hpp"

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/nodes/nodes.hpp"
#include "tyr/planning/states/state_repository.hpp"

#include <urd/elements/view.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
LabeledNodeBuilder<Kind> get_labeled_node(const StateRepository<Kind>& repository, const urd::data<LabeledNode<Kind>>& node)
{
    auto labeled = LabeledNodeBuilder<Kind>();
    urd::store(labeled.label, node.label);
    urd::builder_of(labeled.node, repository.builders()) = get_node(repository, node.node);
    return labeled;
}

template LabeledNodeBuilder<GroundTag> get_labeled_node(const StateRepository<GroundTag>&, const urd::data<LabeledNode<GroundTag>>&);
template LabeledNodeBuilder<LiftedTag> get_labeled_node(const StateRepository<LiftedTag>&, const urd::data<LabeledNode<LiftedTag>>&);

}
