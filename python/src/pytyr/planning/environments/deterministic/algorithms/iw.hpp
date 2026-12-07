// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_HPP_

#include "pytyr/planning/planning.hpp"

#include <nanobind/trampoline.h>

namespace tyr::planning::iw
{

template<TaskKind Kind>
class PyEventHandler : public EventHandler<Kind>
{
public:
    using Base = EventHandler<Kind>;

    NB_TRAMPOLINE(Base);

    void on_start_search(ygg::uint_t max_arity) override { NB_OVERRIDE_PURE(on_start_search, max_arity); }

    void on_start_arity(ygg::uint_t arity) override { NB_OVERRIDE_PURE(on_start_arity, arity); }

    void on_end_arity(ygg::uint_t arity, tyr::planning::SearchStatus status) override { NB_OVERRIDE_PURE(on_end_arity, arity, status); }

    void on_end_search(tyr::planning::SearchStatus status, const tyr::planning::Statistics& statistics) override
    { NB_OVERRIDE_PURE(on_end_search, status, statistics); }

    void on_solved(ygg::uint_t arity) override { NB_OVERRIDE_PURE(on_solved, arity); }

    [[nodiscard]] const Statistics<Kind>& statistics() const override { NB_OVERRIDE_PURE(statistics); }
};

template<TaskKind Kind>
void bind_statistics(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = Statistics<Kind>;

    auto cls = nb::class_<T>(m, name.c_str())  //
                   .def(nb::init<>())
                   .def("clear", &T::clear)
                   .def("set_solution_arity", &T::set_solution_arity, "arity"_a)
                   .def("solution_arity", &T::solution_arity);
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
        .def_rw("goal_strategy", &T::goal_strategy)
        .def_rw("search_budget", &T::search_budget)
        .def_rw("random_seed", &T::random_seed)
        .def_rw("shuffle_successors", &T::shuffle_successors);
}

template<TaskKind Kind>
void bind_solver(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = Solver<Kind>;

    nb::class_<T>(m, name.c_str())
        .def(nb::init<brfs::Solver<Kind>, ygg::uint_t, Options<Kind>>(), "brfs_solver"_a, "max_arity"_a = MaxArity, "options"_a = Options<Kind>())
        .def_prop_ro("brfs_solver", &T::brfs_solver)
        .def_prop_rw(
            "max_arity",
            [](const T& self) { return self.max_arity(); },
            [](T& self, ygg::uint_t max_arity) { self.max_arity() = max_arity; })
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
        [](brfs::Solver<Kind>& brfs_solver, ygg::uint_t max_arity, const Options<Kind>& options) { return find_solution(brfs_solver, max_arity, options); },
        nb::call_guard<nb::gil_scoped_release>(),
        nb::keep_alive<0, 1>(),
        "brfs_solver"_a,
        "max_arity"_a,
        "options"_a);
}

template<TaskKind Kind>
void bind_event_handler(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = EventHandler<Kind>;

    nb::class_<T, PyEventHandler<Kind>>(m, name.c_str())
        .def(nb::init<>())
        .def("on_start_search", &T::on_start_search, "max_arity"_a)
        .def("on_start_arity", &T::on_start_arity, "arity"_a)
        .def("on_end_arity", &T::on_end_arity, "arity"_a, "status"_a)
        .def("on_end_search", &T::on_end_search, "status"_a, "statistics"_a)
        .def("on_solved", &T::on_solved, "arity"_a)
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

}  // namespace tyr::planning::iw

#endif
