// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLANS_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_PLANS_PLANS_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/plans/plan_view.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>

namespace tyr::planning
{

/// A plan, a builder only (stored nowhere): its builder and its builder's views, borrowed and owned.
template<TaskKind Kind>
void bind_plans(nb::module_& m)
{
    urd::python::bind_builder_kind<Plan<DeterministicTag, Kind>, StateRepository<Kind>>(m);
    bind_plan_serialization<Kind>();
}

}  // namespace tyr::planning

#endif
