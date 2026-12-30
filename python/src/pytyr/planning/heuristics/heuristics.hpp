// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_HEURISTICS_HEURISTICS_HPP_
#define TYR_PYTHON_PLANNING_HEURISTICS_HEURISTICS_HPP_

#include "pytyr/planning/module.hpp"

#include <concepts>
#include <memory>
#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/trampoline.h>
#include <optional>
#include <string>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/heuristics/blind.hpp>
#include <tyr/planning/heuristics/goal_count.hpp>
#include <tyr/planning/heuristics/heuristic.hpp>
#include <tyr/planning/heuristics/landmark_count.hpp>
#include <tyr/planning/heuristics/lmcut.hpp>
#include <tyr/planning/heuristics/rpg_add.hpp>
#include <tyr/planning/heuristics/rpg_ff.hpp>
#include <tyr/planning/heuristics/rpg_max.hpp>
#include <tyr/planning/states/state_view.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/values/dense_set.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <utility>

namespace tyr::planning
{

template<TaskKind Kind>
class PyHeuristic : public Heuristic<Kind>
{
public:
    using Base = Heuristic<Kind>;
    using Base::evaluate;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override { NB_OVERRIDE_PURE(set_goal, goal); }

    ygg::float_t evaluate(const StateBuilderView<Kind>& state) override { NB_OVERRIDE_PURE(evaluate, state); }

    HeuristicPtr<Kind> make_worker() const override { NB_OVERRIDE_PURE(make_worker); }

    /// A Python override returns None or a set; the set is kept here so the returned pointer stays valid until the next call.
    const urd::Set<formalism::ActionRowView>* relaxed_plan() const override
    {
        constexpr uint64_t nb_hash = nanobind::detail::str_hash("relaxed_plan");
        nanobind::detail::ticket nb_ticket(nb_trampoline, "relaxed_plan", nb_hash, false);
        if (!nb_ticket.key.is_valid())
            return Base::relaxed_plan();
        m_relaxed_plan = nb::cast<std::optional<urd::Set<formalism::ActionRowView>>>(nb_trampoline.base().attr(nb_ticket.key)());
        return m_relaxed_plan ? &*m_relaxed_plan : nullptr;
    }

private:
    // The inherited constructors keep the access of the base constructors.
    NB_TRAMPOLINE(Base);

    mutable std::optional<urd::Set<formalism::ActionRowView>> m_relaxed_plan;
};

template<TaskKind Kind>
void bind_heuristic(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = Heuristic<Kind>;

    nb::class_<T, PyHeuristic<Kind>>(m, name.c_str())  //
        .def(nb::init<>())
        .def("task", &T::task, nb::rv_policy::reference_internal, "The task it was made for, or None if it evaluates the states of any.")
        .def("set_goal", &T::set_goal, "goal"_a)
        .def("evaluate",
             &T::evaluate,
             "state"_a,
             "A search calls it with views it owns, valid during the call: keep one by copying it (a registered state: state.pack(); a state: "
             "StateBuilder.assign).",
             nb::call_guard<nb::gil_scoped_release>())
        // An optional, not the pointer: nanobind writes `| None` into the signature only for std::optional.
        .def("relaxed_plan",
             [](const T& self) -> std::optional<urd::Set<formalism::ActionRowView>>
             {
                 const auto* plan = self.relaxed_plan();
                 return plan ? std::optional(*plan) : std::nullopt;
             });
}

template<TaskKind Kind>
void bind_blind_heuristic(nb::module_& m, const std::string& name)
{
    using T = BlindHeuristic<Kind>;

    nb::class_<T, Heuristic<Kind>>(m, name.c_str())  //
        .def(nb::init<>());
}

template<TaskKind Kind>
void bind_goal_count_heuristic(nb::module_& m, const std::string& name)
{
    using T = GoalCountHeuristic<Kind>;

    nb::class_<T, Heuristic<Kind>>(m, name.c_str())  //
        .def(nb::init<std::shared_ptr<const Task<Kind>>>(), nb::arg("task"));
}

template<TaskKind Kind>
void bind_landmark_count_heuristic(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = LandmarkCountHeuristic<Kind>;

    nb::class_<T, Heuristic<Kind>>(m, name.c_str(), "The landmarks that a path has still to reach: for sequential searches.")
        .def(nb::init<TaskPtr<Kind>, bool>(), "task"_a, "positive_normal_form"_a = default_positive_normal_form<Kind>)
        .def(nb::init<RPGProgramPtr<Kind>>(), "program"_a);
}

/// The RPG heuristics and LM-cut, which has no rules to split.
template<TaskKind Kind, typename T>
void bind_task_heuristic(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;

    auto cls = nb::class_<T, Heuristic<Kind>>(m, name.c_str());
    if constexpr (std::constructible_from<T, TaskPtr<Kind>, CostMode, bool, bool>)
        cls.def(nb::init<TaskPtr<Kind>, CostMode, bool, bool>(),
                "task"_a,
                "cost_mode"_a = CostMode::UNIT,
                "split_rules"_a = true,
                "positive_normal_form"_a = default_positive_normal_form<Kind>);
    else
        cls.def(nb::init<TaskPtr<Kind>, CostMode, bool>(),
                "task"_a,
                "cost_mode"_a = CostMode::UNIT,
                "positive_normal_form"_a = default_positive_normal_form<Kind>);
    cls.def(nb::init<RPGProgramPtr<Kind>>(), "program"_a, "Evaluates a relaxed program, which heuristics may share.");
}

}  // namespace tyr::planning

#endif
