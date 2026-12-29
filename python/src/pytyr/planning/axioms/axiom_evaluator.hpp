// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_AXIOMS_AXIOM_EVALUATOR_HPP_
#define TYR_PYTHON_PLANNING_AXIOMS_AXIOM_EVALUATOR_HPP_

#include "pytyr/planning/module.hpp"

#include <memory>
#include <nanobind/nanobind.h>
#include <nanobind/stl/shared_ptr.h>
#include <string>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_builder.hpp>
#include <tyr/planning/environments/successors/successors.hpp>
#include <tyr/planning/tasks/task.hpp>
#include <urd/python/bindings.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
void bind_axiom_evaluator(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = AxiomEvaluator<Kind>;

    nb::class_<T>(m, name.c_str())
        .def(nb::new_(&T::create), "task"_a)
        .def(
            "extend",
            [](T& self, const StateForm<Kind>& state) { return self.extend(urd::unpacked(state)); },
            "state"_a,
            nb::keep_alive<0, 2>(),
            "The state extended by the derived atoms that the axioms give in it.")
        .def(
            "extend",
            [](T& self, const NodeForm<Kind>& node) { return self.extend(urd::unpacked(node)); },
            "node"_a,
            nb::keep_alive<0, 2>(),
            "The node, its state extended.");
}

}  // namespace tyr::planning

#endif
