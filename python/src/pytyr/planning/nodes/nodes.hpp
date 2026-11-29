// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_NODES_NODES_HPP_
#define TYR_PYTHON_PLANNING_NODES_NODES_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/nodes/node_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>

namespace tyr::planning
{

/// A search node, as a stored record (S4): its index, record, builder and interned view, and its views (a builder's
/// borrowed and owned view, a record's borrowed and owned view: a node handed out on its own is owned), each borrowed
/// as C++ names them.
template<TaskKind Kind>
void bind_nodes(nb::module_& m)
{
    urd::python::bind_record<Node<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_record_views<Node<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_view<OwnedNodeBuilderView<Kind>>(m);
    urd::python::bind_view<OwnedNodeRecordView<Kind>>(m);
    urd::python::bind_view<SharedNodeBuilderView<Kind>>(m);
    bind_node_serialization<Kind>();
}

}  // namespace tyr::planning

#endif
