// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SIW_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SIW_HPP_

#include "pytyr/planning/planning.hpp"

#include <nanobind/trampoline.h>

namespace tyr::planning::siw
{

template<TaskKind Kind>
class PyEventHandler : public EventHandler<Kind>
{
public:
    using Base = EventHandler<Kind>;

    NB_TRAMPOLINE(Base);

    void on_start_search() override { NB_OVERRIDE_PURE(on_start_search); }

    void on_start_subsearch(ygg::uint_t subsearch_index) override { NB_OVERRIDE_PURE(on_start_subsearch, subsearch_index); }

    void add_subsearch_statistics(const tyr::planning::Statistics& search_statistics, const iw::Statistics<Kind>& solver_statistics) override
    { NB_OVERRIDE_PURE(add_subsearch_statistics, search_statistics, solver_statistics); }

    void on_end_subsearch(ygg::uint_t subsearch_index, tyr::planning::SearchStatus status) override
    { NB_OVERRIDE_PURE(on_end_subsearch, subsearch_index, status); }

    void on_end_search(tyr::planning::SearchStatus status, const tyr::planning::Statistics& statistics) override
    { NB_OVERRIDE_PURE(on_end_search, status, statistics); }

    void on_solved(const PlanBuilderView<DeterministicTag, Kind>& plan) override { NB_OVERRIDE_PURE(on_solved, plan); }

    [[nodiscard]] const Statistics<Kind>& statistics() const override { NB_OVERRIDE_PURE(statistics); }
};

template<TaskKind Kind>
void bind_statistics(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = Statistics<Kind>;

    auto cls = nb::class_<T>(m, name.c_str())
                   .def(nb::init<>())
                   .def("clear", &T::clear)
                   .def("add_effective_width", &T::add_effective_width, "width"_a)
                   .def("maximum_effective_width", &T::maximum_effective_width)
                   .def("average_effective_width", &T::average_effective_width)
                   .def("num_solved_subsearches", &T::num_solved_subsearches);
    ygg::add_print(cls);
}

template<TaskKind Kind>
void bind_options(nb::module_& m, const std::string& name)
{
    using T = Options<Kind>;

    nb::class_<T>(m, name.c_str())
        .def(nb::init<>())
        .def_prop_rw(
            "start_node",
            [](const T& self) { return self.start_node; },
            [](T& self, const std::optional<NodeForm<Kind>>& node)
            {
                // A node of any form, kept by its state's key (keyed_node) through its repository.
                if (node.has_value())
                    self.start_node.emplace(keyed_node<Kind>(*node), &node->context());
                else
                    self.start_node.reset();
            },
            nb::for_setter(nb::keep_alive<1, 2>()))
        .def_rw("event_handler", &T::event_handler)
        .def_rw("subgoal_strategy", &T::subgoal_strategy)
        .def_rw("goal_strategy", &T::goal_strategy)
        .def_rw("max_num_subsearches", &T::max_num_subsearches);
}

template<TaskKind Kind>
void bind_solver(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = Solver<Kind>;

    nb::class_<T>(m, name.c_str())
        .def(nb::init<iw::Solver<Kind>, Options<Kind>>(), "iw_solver"_a, "options"_a = Options<Kind>())
        .def_prop_ro("iw_solver", &T::iw_solver)
        .def_prop_rw(
            "options",
            [](T& self) -> Options<Kind>& { return self.options(); },
            [](T& self, Options<Kind> options) { self.options() = std::move(options); },
            nb::rv_policy::reference_internal)
        .def("solve", &T::solve, nb::call_guard<nb::gil_scoped_release>(), nb::keep_alive<0, 1>());
}

template<TaskKind Kind>
void bind_find_solution(nb::module_& m, const std::string& py_name)
{
    using namespace nb::literals;
    m.def(
        py_name.c_str(),
        [](iw::Solver<Kind>& iw_solver, const Options<Kind>& options) { return find_solution(iw_solver, options); },
        nb::call_guard<nb::gil_scoped_release>(),
        nb::keep_alive<0, 1>(),
        "iw_solver"_a,
        "options"_a);
}

template<TaskKind Kind>
void bind_event_handler(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = EventHandler<Kind>;

    nb::class_<T, PyEventHandler<Kind>>(m, name.c_str())
        .def(nb::init<>())
        .def("on_start_search", &T::on_start_search)
        .def("on_start_subsearch", &T::on_start_subsearch, "subsearch_index"_a)
        .def("add_subsearch_statistics", &T::add_subsearch_statistics, "search_statistics"_a, "solver_statistics"_a)
        .def("on_end_subsearch", &T::on_end_subsearch, "subsearch_index"_a, "status"_a)
        .def("on_end_search", &T::on_end_search, "status"_a, "statistics"_a)
        .def("on_solved", &T::on_solved, "plan"_a, "A search calls it with views it owns, valid during the call: keep one by copying it (plan.pack()).")
        .def("statistics", &T::statistics, nb::rv_policy::reference_internal);
}

template<TaskKind Kind>
void bind_default_event_handler(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = DefaultEventHandler<Kind>;

    nb::class_<T, EventHandler<Kind>>(m, name.c_str())  //
        .def(nb::init<size_t>(), "verbosity"_a = 0)
        .def("statistics", &T::statistics, nb::rv_policy::reference_internal);
}

template<TaskKind Kind>
void bind_module_definitions_impl(nb::module_& m)
{
    bind_statistics<Kind>(m, "Statistics");
    bind_options<Kind>(m, "Options");
    bind_solver<Kind>(m, "Solver");
    bind_find_solution<Kind>(m, "find_solution");
    bind_event_handler<Kind>(m, "EventHandler");
    bind_default_event_handler<Kind>(m, "DefaultEventHandler");
}

}  // namespace tyr::planning::siw

#endif
