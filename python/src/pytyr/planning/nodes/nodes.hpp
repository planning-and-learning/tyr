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

#ifndef TYR_PYTHON_PLANNING_NODES_NODES_HPP_
#define TYR_PYTHON_PLANNING_NODES_NODES_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/nodes/node_view.hpp>
#include <tyr/planning/nodes/nodes.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>

namespace tyr::planning
{

/// A search node, as a stored record (S4): its index, record, builder and interned view, and its views (a builder's
/// borrowed and owned view, a record's borrowed and owned view: a node handed out on its own is owned), each borrowed
/// view bound before the owned one, which lends it; and the functions that make a node (tyr/planning/nodes/nodes.hpp),
/// as C++ names them.
template<TaskKind Kind>
void bind_nodes(nb::module_& m)
{
    using namespace nb::literals;
    urd::python::bind_record<Node<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_record_views<Node<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_view<OwnedNodeBuilderView<Kind>>(m);
    urd::python::bind_view<OwnedNodeRecordView<Kind>>(m);
    bind_node_serialization<Kind>();

    m.def(
        "get_initial_node",
        [](StateRepository<Kind>& repository, AxiomEvaluator<Kind>& axiom_evaluator) { return tyr::planning::get_initial_node(repository, axiom_evaluator); },
        "repository"_a,
        "axiom_evaluator"_a);
    m.def(
        "get_node",
        [](const StateRepository<Kind>& repository, urd::index<State<Kind>> state_index)
        { return OwnedNodeBuilderView<Kind>(tyr::planning::get_node(repository, state_index), &repository); },
        "repository"_a,
        "state_index"_a);
    m.def(
        "get_node",
        [](const StateRepository<Kind>& repository, const urd::data<Node<Kind>>& node)
        { return OwnedNodeBuilderView<Kind>(tyr::planning::get_node(repository, node), &repository); },
        "repository"_a,
        "node"_a);
    m.def(
        "get_node",
        [](const StateRepository<Kind>& repository, urd::index<Node<Kind>> node)
        { return OwnedNodeBuilderView<Kind>(tyr::planning::get_node(repository, node), &repository); },
        "repository"_a,
        "node"_a);
    // A node's record through its repository, kept apart from the node: what a search takes as its start node.
    m.def("packed_node", [](const NodeBuilderView<Kind>& node) { return OwnedNodeRecordView<Kind>(node.pack(), &node.context()); }, "node"_a);
}

}  // namespace tyr::planning

#endif
