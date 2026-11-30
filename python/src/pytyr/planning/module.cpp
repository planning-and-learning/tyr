// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "module.hpp"

#include "pytyr/module.hpp"
#include "pytyr/planning/ground/module.hpp"
#include "pytyr/planning/lifted/module.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/astar_eager.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_budget.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/symbolic_expression.hpp"
#include "tyr/planning/successors/symbolic_scope.hpp"
#include "tyr/planning/successors/schedule_program.hpp"
#include "tyr/planning/successors/z3_solver.hpp"
#include "tyr/planning/successors/transition_data.hpp"

#include <cstdint>
#include <fmt/format.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/chrono.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <urd/python/bindings.hpp>
#include <urd/python/sequences/sequence.hpp>
#include <yggdrasil/python/bindings.hpp>
#include <yggdrasil/python/serialization.hpp>

namespace tyr::planning
{
namespace
{
/// What a transition does, and its label (the same classes for both kinds of task).
void bind_transition(nb::module_& m)
{
    nb::enum_<TransitionKind>(m, "TransitionKind")
        .value("APPLY", TransitionKind::APPLY)
        .value("START", TransitionKind::START)
        .value("END", TransitionKind::END)
        .value("TIMED_LITERAL", TransitionKind::TIMED_LITERAL)
        .value("INITIAL", TransitionKind::INITIAL);
    // A state's temporal part (a state's temporal storage's parts): its open durative actions (each its action binding's
    // key: Repository.view gives its row), its frontier (the time points a new happening is ordered after, internal
    // numbering), how many timed initial literals happened, and its temporal network over the frontier (the origin first).
    // A bound on a difference of time points: value, and whether it excludes the value (< or > in a duration constraint).
    auto bound = nb::class_<TemporalBound>(m, "TemporalBound");
    urd::python::bind_fields(bound);
    auto open_action = nb::class_<OpenAction>(m, "OpenAction");
    urd::python::bind_fields(open_action);
    auto frontier_entry = nb::class_<FrontierEntry>(m, "FrontierEntry");
    urd::python::bind_fields(frontier_entry);
    // The durations a state still reads, and the values and constraints over them: expressions in a pool of nodes (a
    // number, a duration variable, or an operation on two earlier nodes); a solver checks a state whose constraints are
    // not all decided (SuccessorGenerator.applicable). The timed effects an open action enabled at its start.
    auto duration = nb::class_<DurationVariable>(m, "DurationVariable");
    urd::python::bind_fields(duration);

    auto symbolic_number = nb::class_<SymbolicNumber>(m, "SymbolicNumber");
    urd::python::bind_fields(symbolic_number);
    auto symbolic_duration = nb::class_<SymbolicDuration>(m, "SymbolicDuration");
    urd::python::bind_fields(symbolic_duration);
    auto symbolic_operation = nb::class_<SymbolicOperation>(m, "SymbolicOperation");
    urd::python::bind_fields(symbolic_operation);
    auto value = nb::class_<SymbolicValue>(m, "SymbolicValue");
    urd::python::bind_fields(value);
    auto constraint = nb::class_<SymbolicConstraint>(m, "SymbolicConstraint");
    urd::python::bind_fields(constraint);
    auto enabled = nb::class_<EnabledEffect>(m, "EnabledEffect");
    urd::python::bind_fields(enabled);
    // An expression over a state's durations (a node's metric_expression and total_cost_expression): its nodes, the
    // expression the root's; its number where it reads none.
    auto expression = nb::class_<SymbolicExpression>(m, "SymbolicExpression");
    urd::python::bind_fields(expression);
    expression.def("number", &SymbolicExpression::number, "Its value where it reads no duration, else None.")
        .def("__str__", [](const SymbolicExpression& expression) { return fmt::format("{}", expression); })
        .def("__repr__", [](const SymbolicExpression& expression) { return fmt::format("{}", expression); });
    // A state's monitors (a state's monitor storage's parts, PDDL 3): each monitor's entry that left its initial formula
    // (a formula of the task's MonitorProgram: Task.monitor_formula writes it; a tracked binding's objects in `objects`),
    // and the precondition preferences' violations so far.
    auto monitor_entry = nb::class_<MonitorEntry>(m, "MonitorEntry");
    urd::python::bind_fields(monitor_entry);
    auto preference_count = nb::class_<PreferenceCount>(m, "PreferenceCount");
    urd::python::bind_fields(preference_count);
    // A state's timeline and monitors (records of its state symbol repository, kind-free: bound once), and the temporal
    // network and frontier a timeline holds in place: records, builders and the views of a state builder's.
    urd::python::bind_index<Timeline>(m);
    urd::python::bind_index<Monitors>(m);
    urd::python::bind_data<TemporalNetwork>(m);
    urd::python::bind_data<Frontier>(m);
    urd::python::bind_data<Timeline>(m);
    urd::python::bind_data<Monitors>(m);
    urd::python::bind_builder<TemporalNetwork, StateSymbolRepository>(m);
    urd::python::bind_builder<Frontier, StateSymbolRepository>(m);
    urd::python::bind_builder<Timeline, StateSymbolRepository>(m);
    urd::python::bind_builder<Monitors, StateSymbolRepository>(m);
    urd::python::bind_view<urd::borrowed_view<TemporalNetwork, StateSymbolRepository, TemporalNetworkBuilder>>(m);
    urd::python::bind_view<urd::borrowed_view<Frontier, StateSymbolRepository, FrontierBuilder>>(m);
    urd::python::bind_view<TimelineBuilderView>(m);
    urd::python::bind_view<MonitorsBuilderView>(m);
    ygg::python::bind_serialization(boost::mp11::mp_list<TimelineBuilderView,
                                                         MonitorsBuilderView,
                                                         urd::borrowed_view<TemporalNetwork, StateSymbolRepository, TemporalNetworkBuilder>,
                                                         urd::borrowed_view<Frontier, StateSymbolRepository, FrontierBuilder>> {});
    urd::python::bind_index<Transition>(m);
    urd::python::bind_data<Transition>(m);
    // The solver of a successor generator (SuccessorGenerator.solver): checks whether a new state's constraints over
    // durations have a schedule; a check with no answer (its timeout, where its options set one) raises SolverUnknown (a
    // RuntimeError).
    nb::class_<Z3SolverOptions>(m, "Z3SolverOptions")
        .def(nb::init<>())
        .def_rw("timeout", &Z3SolverOptions::timeout, "How long a check may take; None: no limit.");
    nb::class_<Z3SolverStatistics>(m, "Z3SolverStatistics")
        .def_ro("checks", &Z3SolverStatistics::checks, "How many checks it ran.")
        .def_ro("time", &Z3SolverStatistics::time, "How long its checks took together.");
    nb::class_<Z3Solver>(m, "Z3Solver")
        .def_prop_rw(
            "options",
            [](const Z3Solver& solver) { return solver.options(); },
            [](Z3Solver& solver, Z3SolverOptions options) { solver.set_options(options); },
            "How it checks (Z3SolverOptions).")
        .def("statistics", &Z3Solver::statistics, nb::rv_policy::copy, "What it did (Z3SolverStatistics).");
    // The exception's Python type lives in the module (nanobind keeps it registered); the binding object is kept.
    static const auto solver_unknown = nb::exception<SolverUnknown>(m, "SolverUnknown", PyExc_RuntimeError);
    static_cast<void>(solver_unknown);
    // What a plan accumulated by a node (total-cost, total-time): what its metric reads.
    auto accumulators = nb::class_<Accumulators>(m, "Accumulators");
    accumulators.def(nb::init<>());
    urd::python::bind_fields(accumulators);
}
}  // namespace

/**
 * bind_module_definitions
 */

void bind_module_definitions(nb::module_& m)
{
    using namespace nb::literals;
    urd::python::bind_index<Worker>(m);

    // The exact changes of a successor state from its source, which the generator writes and registration stores.
    nb::class_<StateDelta>(m, "StateDelta").def(nb::init<>());

    nb::class_<SearchBudget>(m, "SearchBudget")
        .def(nb::init<std::optional<ygg::uint_t>, std::optional<std::chrono::steady_clock::duration>>(),
             "max_num_states"_a = nb::none(),
             "max_time"_a = nb::none())
        .def_rw("max_num_states", &SearchBudget::max_num_states)
        .def_rw("max_time", &SearchBudget::max_time);

    /**
     * SearchStatus
     */

    nb::enum_<SearchStatus>(m, "SearchStatus")
        .value("IN_PROGRESS", SearchStatus::IN_PROGRESS)
        .value("OUT_OF_TIME", SearchStatus::OUT_OF_TIME)
        .value("OUT_OF_STATES", SearchStatus::OUT_OF_STATES)
        .value("FAILED", SearchStatus::FAILED)
        .value("EXHAUSTED", SearchStatus::EXHAUSTED)
        .value("CYCLE", SearchStatus::CYCLE)
        .value("SOLVED", SearchStatus::SOLVED)
        .value("UNSOLVABLE", SearchStatus::UNSOLVABLE);

    /**
     * CostMode
     */

    nb::enum_<CostMode>(m, "CostMode").value("UNIT", CostMode::UNIT).value("GENERAL", CostMode::GENERAL);

    nb::enum_<DistHashMode>(m, "DistHashMode").value("RANDOM", DistHashMode::RANDOM).value("LMCUT", DistHashMode::LMCUT);

    nb::enum_<astar_eager::ParallelSearchMode>(m, "ParallelSearchMode")
        .value("SYNCHRONOUS", astar_eager::ParallelSearchMode::SYNCHRONOUS)
        .value("ASYNCHRONOUS", astar_eager::ParallelSearchMode::ASYNCHRONOUS);

    bind_transition(m);

    auto ground_module = m.def_submodule("ground");
    bind_ground_module_definitions(ground_module);

    auto lifted_module = m.def_submodule("lifted");
    bind_lifted_module_definitions(lifted_module);

    /**
     * Statistics
     */

    auto statistics_cls = nb::class_<Statistics>(m, "Statistics")
                              .def(nb::init<>())
                              .def("clear", &Statistics::clear)
                              .def("increment_num_generated_successors", &Statistics::increment_num_generated_successors)
                              .def("increment_num_expanded", &Statistics::increment_num_expanded)
                              .def("increment_num_deadends", &Statistics::increment_num_deadends)
                              .def("increment_num_pruned", &Statistics::increment_num_pruned)
                              .def("increment_num_generated_candidates", &Statistics::increment_num_generated_candidates, "transferred"_a)
                              .def("num_generated_successors", &Statistics::num_generated_successors)
                              .def("num_expanded", &Statistics::num_expanded)
                              .def("num_deadends", &Statistics::num_deadends)
                              .def("num_pruned", &Statistics::num_pruned)
                              .def("num_generated_candidates", &Statistics::num_generated_candidates)
                              .def("num_transferred_candidates", &Statistics::num_transferred_candidates)
                              .def("communication_overhead", &Statistics::communication_overhead)
                              .def("num_registered_states", &Statistics::num_registered_states)
                              .def("state_storage_memory_usage", &Statistics::state_storage_memory_usage)
                              .def("action_bindings_memory_usage", &Statistics::action_bindings_memory_usage)
                              .def("predicate_bindings_memory_usage", &Statistics::predicate_bindings_memory_usage)
                              .def("axiom_bindings_memory_usage", &Statistics::axiom_bindings_memory_usage)
                              .def("function_bindings_memory_usage", &Statistics::function_bindings_memory_usage)
                              .def("search_time", &Statistics::search_time)
                              .def("current_search_time", &Statistics::current_search_time)
                              .def("idle_time", &Statistics::idle_time)
                              .def("num_destination_lock_acquisitions", &Statistics::num_destination_lock_acquisitions)
                              .def("destination_lock_wait_time", &Statistics::destination_lock_wait_time)
                              .def("destination_lock_hold_time", &Statistics::destination_lock_hold_time);
    ygg::add_print(statistics_cls);

    auto progress_statistics_cls = nb::class_<ProgressStatistics>(m, "ProgressStatistics")
                                       .def(nb::init<>())
                                       .def("add_snapshot", &ProgressStatistics::add_snapshot, "statistics"_a)
                                       .def("clear", &ProgressStatistics::clear)
                                       .def("empty", &ProgressStatistics::empty)
                                       .def("size", &ProgressStatistics::size)
                                       .def("snapshots", &ProgressStatistics::snapshots, nb::rv_policy::copy);
    ygg::add_print(progress_statistics_cls);
}

}  // namespace tyr::planning
