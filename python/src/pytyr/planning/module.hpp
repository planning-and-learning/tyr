// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_MODULE_HPP_
#define TYR_PYTHON_PLANNING_MODULE_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/trampoline.h>
// A view handed to Python keeps its context alive through this caster: every source of the planning bindings sees
// it here, so that no source returns a view without it.
#include <urd/elements/child.hpp>
#include <urd/python/owner.hpp>
#include <variant>

namespace nb = nanobind;

namespace tyr::planning
{

extern void bind_module_definitions(nb::module_& m);

// The serialization hooks (pyyggdrasil.serialization) of a task kind's views: each defined in its component's
// serialization.cpp (its own source, instantiated per kind), called where the component's views are bound.

/// Of the state views.
template<TaskKind Kind>
void bind_state_serialization();

/// Of the node views.
template<TaskKind Kind>
void bind_node_serialization();

/// Of the plan views.
template<TaskKind Kind>
void bind_plan_serialization();

/// Of the label views.
template<TaskKind Kind>
void bind_successor_serialization();

/// Of the successor views of environment E and its parts' builder views.
template<EnvironmentTag E, TaskKind Kind>
void bind_environment_successor_serialization();

/// A node as Python passes one where a node is taken: a builder's view (or one that owns or shares it, which converts).
template<TaskKind Kind>
using NodeForm = urd::child_view<UnextendedNode<Kind>, StateRepository<Kind>>;

/// A node as Python passes one to enumerate its transitions: one extended already, or not.
template<TaskKind Kind>
using SourceForm = std::variant<ExtendedNodeBuilderView<Kind>, NodeForm<Kind>>;

/// A state as Python passes one where a state is taken: its interned view, or a builder's view (or one that owns or shares
/// it, which converts).
template<TaskKind Kind>
using StateForm = urd::child_view<UnextendedState<Kind>, StateRepository<Kind>>;

}  // namespace tyr::planning

#endif
