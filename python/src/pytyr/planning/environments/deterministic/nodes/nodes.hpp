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

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_NODES_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_NODES_NODES_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>

namespace tyr::planning
{

/// A labeled node, as a record (S4): its record, builder, and views (a builder's borrowed and owned view, a record's
/// borrowed and owned view: a node handed out on its own is owned), each borrowed view bound before the owned one,
/// which lends it.
template<TaskKind Kind>
void bind_labeled_nodes(nb::module_& m)
{
    urd::python::bind_data<LabeledNode<Kind>>(m);
    urd::python::bind_builder<LabeledNode<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_record_views<LabeledNode<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_view<OwnedLabeledNodeBuilderView<Kind>>(m);
    urd::python::bind_view<OwnedLabeledNodeRecordView<Kind>>(m);
    bind_labeled_node_serialization<Kind>();
}

}  // namespace tyr::planning

#endif
