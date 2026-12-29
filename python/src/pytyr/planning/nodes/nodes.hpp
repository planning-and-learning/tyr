// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_NODES_NODES_HPP_
#define TYR_PYTHON_PLANNING_NODES_NODES_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/nodes/unextended_node_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>

namespace tyr::planning
{

/// A search node, a builder only (stored nowhere): its builder and its views (borrowed, owned: a node handed out on its
/// own, and shared: what unpack() gives), as C++ names them.
template<TaskKind Kind>
void bind_nodes(nb::module_& m)
{
    urd::python::bind_builder_kind<UnextendedNode<Kind>, StateRepository<Kind>>(m);
    urd::python::bind_view<SharedUnextendedNodeBuilderView<Kind>>(m);
    // An extended node is made by AxiomEvaluator.extend only: its views.
    urd::python::bind_view<ExtendedNodeBuilderView<Kind>>(m);
    urd::python::bind_view<OwnedExtendedNodeBuilderView<Kind>>(m);
    bind_node_serialization<Kind>();
}

}  // namespace tyr::planning

#endif
