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
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
void bind_axiom_evaluator(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = AxiomEvaluator<Kind>;

    nb::class_<T>(m, name.c_str())
        .def(nb::new_(&T::create), "task"_a, "execution_context"_a)
        .def(
            "extend",
            [](T& self, SuccessorBuilder<DeterministicTag, Kind>& successor, const StateRepository<Kind>& state_repository)
            { self.extend(successor, state_repository); },
            "successor"_a,
            "state_repository"_a)
        .def(
            "extend",
            [](T& self, SuccessorBuilder<NondeterministicTag, Kind>& successor, const StateRepository<Kind>& state_repository)
            { self.extend(successor, state_repository); },
            "successor"_a,
            "state_repository"_a)
        .def(
            "extend",
            [](T& self, SuccessorBuilder<ProbabilisticTag, Kind>& successor, const StateRepository<Kind>& state_repository)
            { self.extend(successor, state_repository); },
            "successor"_a,
            "state_repository"_a)
        .def(
            "extend",
            [](T& self, SuccessorBuilder<GeneralTag, Kind>& successor, const StateRepository<Kind>& state_repository)
            { self.extend(successor, state_repository); },
            "successor"_a,
            "state_repository"_a,
            "The axiom step for a successor of any environment, in place: closes its states (read through `state_repository`) "
            "under the axioms, but those the lookup found registered.");
}

}  // namespace tyr::planning

#endif
