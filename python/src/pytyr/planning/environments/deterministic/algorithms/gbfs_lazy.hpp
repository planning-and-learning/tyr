/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_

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

    nb::class_<T>(m, name.c_str())
        .def(nb::init<>())
        .def_rw("start_node", &T::start_node, nb::for_setter(nb::keep_alive<1, 2>()))
        .def_rw("event_handler", &T::event_handler)
        .def_rw("pruning_strategy", &T::pruning_strategy)
        .def_rw("goal_strategy", &T::goal_strategy)
        .def_rw("search_budget", &T::search_budget)
        .def_rw("cost_mode", &T::cost_mode)
        .def_rw("use_preferred_actions", &T::use_preferred_actions)
        .def_rw("boost_preferred_queue", &T::boost_preferred_queue)
        .def_rw("num_search_workers", &T::num_search_workers)
        .def_rw("dist_hash_mode", &T::dist_hash_mode)
        .def_rw("collect_destination_lock_statistics", &T::collect_destination_lock_statistics)
        .def_rw("random_seed", &T::random_seed)
        .def_rw("shuffle_labeled_succ_nodes", &T::shuffle_labeled_succ_nodes);
}

template<TaskKind Kind>
void bind_solver(nb::module_& m, const std::string& name)
{
    using T = Solver<Kind>;

    nb::class_<T>(m, name.c_str())
        .def(nb::init<>())
        .def_rw("task", &T::task)
        .def_rw("state_repository", &T::state_repository)
        .def_rw("axiom_evaluator", &T::axiom_evaluator)
        .def_rw("successor_generator", &T::successor_generator)
        .def_rw("heuristic", &T::heuristic)
        .def_rw("options", &T::options)
        .def("solve", &T::solve, nb::call_guard<nb::gil_scoped_release>(), nb::keep_alive<0, 1>());
}

template<TaskKind Kind>
void bind_find_solution(nb::module_& m, const std::string& py_name)
{
    using namespace nb::literals;
    m.def(
        py_name.c_str(),
        [](Task<Kind>& task,
           StateRepository<Kind>& state_repository,
           AxiomEvaluator<Kind>& axiom_evaluator,
           SuccessorGenerator<Kind>& successor_generator,
           Heuristic<Kind>& heuristic,
           const Options<Kind>& options) { return find_solution(task, state_repository, axiom_evaluator, successor_generator, heuristic, options); },
        nb::call_guard<nb::gil_scoped_release>(),
        nb::keep_alive<0, 2>(),
        "task"_a,
        "state_repository"_a,
        "axiom_evaluator"_a,
        "successor_generator"_a,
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
