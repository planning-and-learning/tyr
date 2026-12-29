// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_STRATEGIES_GOAL_HPP_
#define TYR_PYTHON_PLANNING_STRATEGIES_GOAL_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/trampoline.h>
#include <string>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/states/unextended_state_view.hpp>
#include <tyr/planning/strategies/goal.hpp>
#include <tyr/planning/tasks/task.hpp>
#include <urd/python/bindings.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
class PyGoalStrategy : public GoalStrategy<Kind>
{
public:
    using Base = GoalStrategy<Kind>;
    using Base::is_dynamic_goal_satisfied;

    NB_TRAMPOLINE(Base);

    [[nodiscard]] GoalStrategyPtr<Kind> make_worker(urd::index<Worker> index) const override { NB_OVERRIDE_PURE(make_worker, index); }

    bool is_static_goal_satisfied(const Task<Kind>& task) override { NB_OVERRIDE_PURE(is_static_goal_satisfied, task); }

    bool is_dynamic_goal_satisfied(const ExtendedStateBuilderView<Kind>& seed_state, const ExtendedStateBuilderView<Kind>& state) override
    { NB_OVERRIDE_PURE(is_dynamic_goal_satisfied, seed_state, state); }

    [[nodiscard]] bool reads_derived_atoms() const override { NB_OVERRIDE(reads_derived_atoms); }

    bool is_unextended_goal_satisfied(const UnextendedStateBuilderView<Kind>& seed_state, const UnextendedStateBuilderView<Kind>& state) override
    { NB_OVERRIDE(is_unextended_goal_satisfied, seed_state, state); }
};

template<TaskKind Kind>
void bind_goal_strategy(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = GoalStrategy<Kind>;

    nb::class_<T, PyGoalStrategy<Kind>>(m, name.c_str())  //
        .def(nb::init<>())
        .def("make_worker", &T::make_worker, "worker_index"_a)
        .def("is_static_goal_satisfied", &T::is_static_goal_satisfied, "task"_a)
        .def("is_dynamic_goal_satisfied",
             &T::is_dynamic_goal_satisfied,
             "seed_state"_a,
             "state"_a,
             "Of extended states (AxiomEvaluator.extend). A search calls it with views it owns, valid during the call: keep the state of one "
             "by copying it (state.unextended().clone()).")
        .def("reads_derived_atoms",
             &T::reads_derived_atoms,
             "Whether the goal reads derived atoms (True by default), the same for every state: a search asks once. One that does not is tested "
             "by is_unextended_goal_satisfied, without evaluating the axioms.")
        .def("is_unextended_goal_satisfied",
             &T::is_unextended_goal_satisfied,
             "seed_state"_a,
             "state"_a,
             "As is_dynamic_goal_satisfied, of states not extended: for a goal that does not read derived atoms only.");
}

template<TaskKind Kind>
void bind_conjunctive_goal_strategy(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = ConjunctiveGoalStrategy<Kind>;

    nb::class_<T, GoalStrategy<Kind>>(m, name.c_str())  //
        .def(nb::init<AxiomEvaluatorPtr<Kind>>(), "axiom_evaluator"_a);
}

template<TaskKind Kind>
void bind_exhaustive_goal_strategy(nb::module_& m, const std::string& name)
{
    using T = ExhaustiveGoalStrategy<Kind>;

    nb::class_<T, GoalStrategy<Kind>>(m, name.c_str())  //
        .def(nb::init<>());
}

}  // namespace tyr::planning

#endif
