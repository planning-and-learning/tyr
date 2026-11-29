// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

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

/// A labeled node, as a stored record (S4): its index, record, builder and interned view, and its views (a builder's
/// borrowed and owned view, a record's borrowed and owned view: a node handed out on its own is owned), each borrowed
/// view bound before the owned one, which lends it.
template<TaskKind Kind>
void bind_labeled_nodes(nb::module_& m)
{
    urd::python::bind_record<LabeledNode<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_record_views<LabeledNode<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_view<OwnedLabeledNodeBuilderView<Kind>>(m);
    urd::python::bind_view<OwnedLabeledNodeRecordView<Kind>>(m);
    bind_labeled_node_serialization<Kind>();
}

}  // namespace tyr::planning

#endif
