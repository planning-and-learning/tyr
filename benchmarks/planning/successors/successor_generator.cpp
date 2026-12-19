// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/successor_generator.hpp"

#include "benchmark_successors.hpp"
#include "common.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/successor_concepts.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <benchmark/benchmark.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>

#if defined(TYR_BENCHMARK_GROUND)
using Kind = tyr::GroundTag;
#else
using Kind = tyr::LiftedTag;
#endif

namespace
{
using tyr::benchmarks::BenchmarkCase;

tyr::planning::TaskPtr<Kind> create_task(const BenchmarkCase& benchmark_case)
{
    auto lifted = tyr::planning::Task<tyr::LiftedTag>::create(tyr::formalism::Parser(benchmark_case.domain).parse_task(benchmark_case.task));
#if defined(TYR_BENCHMARK_GROUND)
    auto ground = lifted->instantiate_ground_task().task;
    if (!ground)
        throw std::runtime_error("Grounding failed.");
    return ground;
#else
    return lifted;
#endif
}

void benchmark_initial_successors(benchmark::State& state, const BenchmarkCase& benchmark_case)
try
{
    // The scratch rows bindings are interned through, reused across iterations.
    auto task = create_task(benchmark_case);
    auto axiom_evaluator = tyr::planning::AxiomEvaluator<Kind>::create(task);
    auto state_repository = tyr::planning::StateRepository<Kind>::create(task);
    auto successor_generator = tyr::planning::SuccessorGenerator<Kind>::create(task);
    const auto initial_node = state_repository->initial_node(*axiom_evaluator);
    auto successors = tyr::planning::SuccessorList<tyr::DeterministicTag, Kind>();

    for ([[maybe_unused]] auto _ : state)
    {
        tyr::benchmarks::labeled_successors(*successor_generator, initial_node, {}, *state_repository, *axiom_evaluator, successors);
        benchmark::DoNotOptimize(successors);
        benchmark::DoNotOptimize(successors.size());
    }

    state.counters["num_successors"] = benchmark::Counter(static_cast<double>(successors.size()));
}
catch (const std::exception& error)
{
    state.SkipWithError(error.what());
}

void benchmark_interned_action_bindings(benchmark::State& state, const BenchmarkCase& benchmark_case)
try
{
    // The scratch rows bindings are interned through, reused across iterations.
    auto task = create_task(benchmark_case);
    auto axiom_evaluator = tyr::planning::AxiomEvaluator<Kind>::create(task);
    auto state_repository = tyr::planning::StateRepository<Kind>::create(task);
    auto successor_generator = tyr::planning::SuccessorGenerator<Kind>::create(task);
    const auto initial_node = state_repository->initial_node(*axiom_evaluator);
    auto bindings = urd::Store<urd::sequence<tyr::formalism::ActionRowView>>();

    for ([[maybe_unused]] auto _ : state)
    {
        tyr::benchmarks::interned_bindings(*successor_generator, initial_node, {}, bindings);
        benchmark::DoNotOptimize(bindings);
        benchmark::DoNotOptimize(bindings.size());
    }

    state.counters["num_successors"] = benchmark::Counter(static_cast<double>(bindings.size()));
}
catch (const std::exception& error)
{
    state.SkipWithError(error.what());
}

}

int main(int argc, char** argv)
try
{
    const auto suite_path = tyr::benchmarks::extract_suite_path(argc, argv);
    benchmark::Initialize(&argc, argv);
    if (benchmark::ReportUnrecognizedArguments(argc, argv))
        return 1;

    for (const auto& benchmark_case : tyr::benchmarks::load_suite(suite_path))
    {
        benchmark::RegisterBenchmark(benchmark_case.name + "/labeled_successors",
                                     [benchmark_case](benchmark::State& state) { benchmark_initial_successors(state, benchmark_case); });
        benchmark::RegisterBenchmark(benchmark_case.name + "/interned_bindings",
                                     [benchmark_case](benchmark::State& state) { benchmark_interned_action_bindings(state, benchmark_case); });
    }

    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
