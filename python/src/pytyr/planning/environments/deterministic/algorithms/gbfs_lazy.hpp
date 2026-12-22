// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_

#include "pytyr/planning/environments/deterministic/algorithms/search_options.hpp"
#include "pytyr/planning/planning.hpp"

#include <nanobind/trampoline.h>

namespace tyr::planning::gbfs_lazy
{

template<TaskKind Kind>
class PyEventHandler : public EventHandler<Kind>
{
public:
    using Base = EventHandler<Kind>;

    NB_TRAMPOLINE(Base);

    void on_start_search(const NodeBuilderView<Kind>& node, ygg::float_t h_value) override { NB_OVERRIDE_PURE(on_start_search, node, h_value); }

    void on_new_best_h_value(ygg::float_t h_value) override { NB_OVERRIDE_PURE(on_new_best_h_value, h_value); }

    void on_end_search(tyr::planning::SearchStatus status, const tyr::planning::Statistics& statistics) override
    { NB_OVERRIDE_PURE(on_end_search, status, statistics); }

    void on_solved(const PlanBuilderView<DeterministicTag, Kind>& plan) override { NB_OVERRIDE_PURE(on_solved, plan); }
};

template<TaskKind Kind>
void bind_options(nb::module_& m, const std::string& name)
{
    using T = Options<Kind>;

    auto options = nb::class_<T>(m, name.c_str());
    bind_search_options<Kind>(options);
    options.def_rw("cost_mode", &T::cost_mode)
        .def_rw("use_preferred_actions", &T::use_preferred_actions)
        .def_rw("boost_preferred_queue", &T::boost_preferred_queue);
}

template<TaskKind Kind>
void bind_solver(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = Solver<Kind>;

    nb::class_<T>(m, name.c_str())
        .def(nb::init<std::shared_ptr<Environment<DeterministicTag, Kind>>, HeuristicPtr<Kind>, Options<Kind>>(),
             "environment"_a,
             "heuristic"_a,
             "options"_a = Options<Kind>())
        .def_prop_ro("environment", &T::environment)
        .def_prop_ro("heuristic", &T::heuristic)
        .def_prop_rw(
            "options",
            nb::overload_cast<>(&T::options),
            [](T& self, Options<Kind> options) { self.options() = std::move(options); },
            nb::rv_policy::reference_internal)
        .def("solve", &T::solve, nb::call_guard<nb::gil_scoped_release>(), nb::keep_alive<0, 1>());
}

template<TaskKind Kind>
void bind_find_solution(nb::module_& m, const std::string& py_name)
{
    using namespace nb::literals;
    m.def(py_name.c_str(),
          &gbfs_lazy::find_solution<Kind>,
          nb::call_guard<nb::gil_scoped_release>(),
          nb::keep_alive<0, 1>(),
          "environment"_a,
          "heuristic"_a,
          "options"_a);
}

template<TaskKind Kind>
void bind_event_handler(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = EventHandler<Kind>;

    nb::class_<T, PyEventHandler<Kind>>(m, name.c_str())
        .def(nb::init<>())
        .def("on_start_search",
             &T::on_start_search,
             "node"_a,
             "h_value"_a,
             "A search calls it with views it owns, valid during the call: keep one by copying it (node.pack()).")
        .def("on_new_best_h_value", &T::on_new_best_h_value, "h_value"_a)
        .def("on_end_search", &T::on_end_search, "status"_a, "statistics"_a)
        .def("on_solved", &T::on_solved, "plan"_a, "A search calls it with views it owns, valid during the call: keep one by copying it (plan.pack()).");
}

template<TaskKind Kind>
void bind_default_event_handler(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = DefaultEventHandler<Kind>;

    nb::class_<T, EventHandler<Kind>>(m, name.c_str()).def(nb::init<size_t>(), "verbosity"_a = 0);
}

template<TaskKind Kind>
void bind_module_definitions_impl(nb::module_& m)
{
    bind_options<Kind>(m, "Options");
    bind_solver<Kind>(m, "Solver");
    bind_find_solution<Kind>(m, "find_solution");
    bind_event_handler<Kind>(m, "EventHandler");
    bind_default_event_handler<Kind>(m, "DefaultEventHandler");
}

}  // namespace tyr::planning::gbfs_lazy

#endif
