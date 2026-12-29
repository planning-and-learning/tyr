// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "module.hpp"

#include "pytyr/module.hpp"
#include "pytyr/options.hpp"
#include "pytyr/planning/ground/module.hpp"
#include "pytyr/planning/lifted/module.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/astar_eager.hpp"
#include "tyr/planning/environments/deterministic/algorithms/distributed.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_budget.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/landmarks.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/happening.hpp"
#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"

#include <cstdint>
#include <fmt/format.h>
#include <nanobind/stl/chrono.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <urd/python/bindings.hpp>
#include <urd/python/graphs.hpp>
#include <urd/python/ranges.hpp>
#include <urd/python/sequences/sequence.hpp>
#include <yggdrasil/python/bindings.hpp>
#include <yggdrasil/python/interrupt.hpp>
#include <yggdrasil/python/serialization.hpp>

namespace tyr::planning
{
namespace
{
/// What a transition does, and its label (the same classes for both kinds of task).
void bind_transition(nb::module_& m)
{
    using namespace nb::literals;
    // A state's temporal part (a state's temporal storage's parts): its frontier's entries (the time points a new
    // happening is ordered after, internal numbering).
    nb::enum_<FrontierRole>(m, "FrontierRole")
        .value("Writer", FrontierRole::Writer)
        .value("Reader", FrontierRole::Reader)
        .value("InvariantEnd", FrontierRole::InvariantEnd);
    auto variable_entry = nb::class_<VariableEntry>(m, "VariableEntry");
    urd::python::bind_fields(variable_entry);
    auto term_entry = nb::class_<TermEntry>(m, "TermEntry");
    urd::python::bind_fields(term_entry);
    // A timepoint of a timeline's temporal network (0: the origin), and a happening as a frontier orders and records it:
    // what it reads, what it reads over all, and what it does (FiredEffects: its facts, numeric and cost effects).
    ygg::bind_unsigned_integer<Timepoint>(m, "Timepoint");
    // A timed effect of a durative action, and a timed initial literal of a task, by position (a timeline's next one).
    ygg::bind_unsigned_integer<TimedEffectPosition>(m, "TimedEffectPosition");
    ygg::bind_unsigned_integer<TimedLiteralPosition>(m, "TimedLiteralPosition");
    nb::class_<FiredNumericEffect>(m, "FiredNumericEffect")
        .def(nb::init<>())
        .def_rw("fterm", &FiredNumericEffect::fterm)
        .def_rw("operation", &FiredNumericEffect::operation)
        .def_rw("operand", &FiredNumericEffect::operand);
    nb::class_<FiredCostEffect>(m, "FiredCostEffect")
        .def(nb::init<>())
        .def_rw("operation", &FiredCostEffect::operation)
        .def_rw("operand", &FiredCostEffect::operand);
    nb::class_<FiredEffects>(m, "FiredEffects")
        .def(nb::init<>())
        .def("clear", &FiredEffects::clear)
        .def("add_delete", &FiredEffects::add_delete, "fact"_a)
        .def("add_add", &FiredEffects::add_add, "fact"_a)
        .def("add_numeric", &FiredEffects::add_numeric, "effect"_a)
        .def("add_cost", &FiredEffects::add_cost, "effect"_a)
        .def("deletes", &FiredEffects::deletes, nb::rv_policy::reference_internal)
        .def("adds", &FiredEffects::adds, nb::rv_policy::reference_internal)
        .def("numerics", &FiredEffects::numerics, nb::rv_policy::reference_internal)
        .def("costs", &FiredEffects::costs, nb::rv_policy::reference_internal)
        .def("writes", nb::overload_cast<urd::index<formalism::FDRVariable<formalism::FluentTag>>>(&FiredEffects::writes, nb::const_), "variable"_a)
        .def("writes", nb::overload_cast<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>>(&FiredEffects::writes, nb::const_), "term"_a)
        .def("writes_any_variable", &FiredEffects::writes_any_variable);
    nb::class_<Reads>(m, "Reads")
        .def(nb::init<>())
        .def_rw("variables", &Reads::variables)
        .def_rw("terms", &Reads::terms)
        .def_rw("every_variable", &Reads::every_variable)
        .def("clear", &Reads::clear)
        .def("reads", nb::overload_cast<urd::index<formalism::FDRVariable<formalism::FluentTag>>>(&Reads::reads, nb::const_), "variable"_a)
        .def("reads", nb::overload_cast<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>>(&Reads::reads, nb::const_), "term"_a);
    nb::class_<Happening>(m, "Happening")
        .def(nb::init<>())
        .def_rw("reads", &Happening::reads)
        .def_rw("over_all", &Happening::over_all)
        .def_rw("effects", &Happening::effects)
        .def("clear", &Happening::clear);
    // The state symbol repository: where a state's timeline is stored (a state repository's, StateRepository.
    // state_symbol_repository), and what a timeline, its temporal network and its frontier are read through (view()).
    nb::class_<StateSymbolRepository>(m, "StateSymbolRepository")
        .def(nb::init<formalism::RepositoryPtr>(), "formalism_repository"_a)
        .def("layer", &StateSymbolRepository::layer);
    // A state's timeline, its open actions (each its action binding's key: Repository.view gives its row, and the timed
    // effects its start enabled) and its network's rows (records of its state symbol repository, kind-free: bound once),
    // and the temporal network and frontier a timeline holds in place: records, builders and the views of a state
    // builder's.
    urd::python::bind_data<TemporalNetwork>(m);
    urd::python::bind_data<Frontier>(m);
    urd::python::bind_builder<TemporalNetwork, StateSymbolRepository>(m);
    urd::python::bind_builder<Frontier, StateSymbolRepository>(m);
    urd::python::bind_record<EnabledEffect, StateSymbolRepository>(m);
    urd::python::bind_record<OpenAction, StateSymbolRepository>(m);
    urd::python::bind_record<TemporalNetworkRow, StateSymbolRepository>(m);
    urd::python::bind_record<Timeline, StateSymbolRepository>(m);
    // The network and frontier a stored timeline holds in place, read through its view.
    urd::python::bind_view<urd::borrowed_view<TemporalNetwork, StateSymbolRepository, urd::data<TemporalNetwork>>>(m);
    urd::python::bind_view<urd::borrowed_view<Frontier, StateSymbolRepository, urd::data<Frontier>>>(m);
    ygg::python::bind_serialization(boost::mp11::mp_list<TimelineBuilderView,
                                                         urd::borrowed_view<TemporalNetwork, StateSymbolRepository, TemporalNetworkBuilder>,
                                                         urd::index_view<TemporalNetworkRow, StateSymbolRepository, urd::index<TemporalNetworkRow>>,
                                                         urd::borrowed_view<Frontier, StateSymbolRepository, FrontierBuilder>,
                                                         urd::index_view<OpenAction, StateSymbolRepository, urd::index<OpenAction>>,
                                                         urd::index_view<EnabledEffect, StateSymbolRepository, urd::index<EnabledEffect>>> {});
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

    ygg::interrupt_on_python_signals();

    bind_options<SearchBudget>(m, "SearchBudget");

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

    nb::enum_<CostMode>(m, "CostMode").value("UNIT", CostMode::UNIT).value("GENERAL", CostMode::GENERAL).value("GENERAL_PLUS_ONE", CostMode::GENERAL_PLUS_ONE);

    // A successor state's changes from its parent's, opaque: what a pruning strategy is handed.
    [[maybe_unused]] const auto state_delta = nb::class_<StateDelta>(m, "StateDelta");
    m.def("distributed_rank", &distributed_rank, "This process's rank in a distributed search started by mpiexec (0 alone).");
    m.def("distributed_size", &distributed_size, "The number of processes of a distributed search started by mpiexec.");

    nb::enum_<StateOwnership>(m, "StateOwnership").value("SHARED", StateOwnership::SHARED).value("DISTRIBUTED", StateOwnership::DISTRIBUTED);

    nb::enum_<DistHashMode>(m, "DistHashMode").value("RANDOM", DistHashMode::RANDOM);

    nb::enum_<astar_eager::LayerSynchronization>(m, "LayerSynchronization")
        .value("BARRIER", astar_eager::LayerSynchronization::BARRIER)
        .value("NONE", astar_eager::LayerSynchronization::NONE);

    // A state's bits as its storages' records hold them (their indices), kind-free: bound once, before the kinds' modules.
    auto state_bit_words = nb::class_<StateBitWords>(m, "StateBitWords");
    urd::python::bind_fields(state_bit_words);

    bind_transition(m);

    auto ground_module = m.def_submodule("ground", "Planning on ground tasks.");
    bind_ground_module_definitions(ground_module);

    auto lifted_module = m.def_submodule("lifted", "Planning on lifted tasks.");
    bind_lifted_module_definitions(lifted_module);

    auto landmark_graph = nb::class_<FactLandmarkGraph>(
        m,
        "FactLandmarkGraph",
        "The literals that hold at some point of every plan, and an edge from A to B where A holds directly before B first does, or, "
        "for a derived B, when it first does.");
    urd::python::bind_graph(landmark_graph);

    /**
     * Statistics
     */

    auto statistics_cls = nb::class_<Statistics>(m, "Statistics")
                              .def(nb::init<>())
                              .def("clear", &Statistics::clear)
                              .def("increment_num_generated_successors", &Statistics::increment_num_generated_successors)
                              .def("increment_num_expanded", &Statistics::increment_num_expanded)
                              .def("increment_num_queue_pops", &Statistics::increment_num_queue_pops)
                              .def("increment_num_deadends", &Statistics::increment_num_deadends)
                              .def("increment_num_pruned", &Statistics::increment_num_pruned)
                              .def("increment_num_generated_candidates", &Statistics::increment_num_generated_candidates, "transferred"_a)
                              .def("num_generated_successors", &Statistics::num_generated_successors)
                              .def("num_expanded", &Statistics::num_expanded)
                              .def("num_queue_pops", &Statistics::num_queue_pops)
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
                              .def("idle_time", &Statistics::idle_time);
    urd::python::add_print(statistics_cls);

    auto progress_statistics_cls = nb::class_<ProgressStatistics>(m, "ProgressStatistics")
                                       .def(nb::init<>())
                                       .def("add_snapshot", &ProgressStatistics::add_snapshot, "statistics"_a)
                                       .def("clear", &ProgressStatistics::clear)
                                       .def("empty", &ProgressStatistics::empty)
                                       .def("size", &ProgressStatistics::size)
                                       .def("snapshots", &ProgressStatistics::snapshots, nb::rv_policy::copy);
    urd::python::add_print(progress_statistics_cls);
}

}  // namespace tyr::planning
