// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "benchmark_successors.hpp"
#include "common.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp"
#include "tyr/planning/heuristics/lmcut.hpp"
#include "tyr/planning/heuristics/rpg_add.hpp"
#include "tyr/planning/heuristics/rpg_ff.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <benchmark/benchmark.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <type_traits>

#if defined(TYR_BENCHMARK_GROUND)
using Kind = tyr::GroundTag;
#else
using Kind = tyr::LiftedTag;
#endif
using Heuristic = tyr::planning::TYR_BENCHMARK_HEURISTIC<Kind>;

namespace
{
class ScopedCoutSilencer
{
public:
    ScopedCoutSilencer() : m_null_stream("/dev/null"), m_old_buffer(std::cout.rdbuf(m_null_stream.rdbuf())) {}

    ~ScopedCoutSilencer() { std::cout.rdbuf(m_old_buffer); }

    ScopedCoutSilencer(const ScopedCoutSilencer&) = delete;
    ScopedCoutSilencer& operator=(const ScopedCoutSilencer&) = delete;
    ScopedCoutSilencer(ScopedCoutSilencer&&) = delete;
    ScopedCoutSilencer& operator=(ScopedCoutSilencer&&) = delete;

private:
    std::ofstream m_null_stream;
    std::streambuf* m_old_buffer;
};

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

void benchmark_gbfs_lazy(benchmark::State& state, const BenchmarkCase& benchmark_case)
try
{
    auto task = create_task(benchmark_case);
    auto initial_h_value = static_cast<ygg::float_t>(0);
    auto cost = static_cast<ygg::float_t>(0);
    auto length = static_cast<std::size_t>(0);
    auto num_expanded = static_cast<uint64_t>(0);
    auto num_generated_successors = static_cast<uint64_t>(0);
    auto solved = false;

    for ([[maybe_unused]] auto _ : state)
    {
        auto axiom_evaluator = tyr::planning::AxiomEvaluator<Kind>::create(task);
        auto state_repository = tyr::planning::StateRepository<Kind>::create(task);
        auto successor_generator = tyr::planning::SuccessorGenerator<Kind>::create(task);
        auto heuristic = Heuristic::create(task);
        auto options = tyr::planning::gbfs_lazy::Options<Kind>();
        const auto initial_node = state_repository->initial_node();
        options.start_node = initial_node;
        const auto initial_state = axiom_evaluator->extend(initial_node.state().unpack());
        initial_h_value = heuristic->evaluate(initial_state);

        auto result = tyr::planning::SearchResult<Kind>();
        {
            const auto silence_cout = ScopedCoutSilencer();
            auto environment = tyr::planning::Environment<tyr::DeterministicTag, Kind>(successor_generator, state_repository, axiom_evaluator);
            result = tyr::planning::gbfs_lazy::find_solution(environment, *heuristic, options);
        }

        num_expanded = result.statistics.num_expanded();
        num_generated_successors = result.statistics.num_generated_successors();
        solved = result.status == tyr::planning::SearchStatus::SOLVED;
        cost = result.plan ? result.plan->cost() : static_cast<ygg::float_t>(0);
        length = result.plan ? result.plan->size() : static_cast<std::size_t>(0);

        benchmark::DoNotOptimize(static_cast<int>(result.status));
        benchmark::DoNotOptimize(initial_h_value);
        benchmark::DoNotOptimize(cost);
        benchmark::DoNotOptimize(length);
        benchmark::DoNotOptimize(num_expanded);
        benchmark::DoNotOptimize(num_generated_successors);
        benchmark::DoNotOptimize(solved);
    }

    state.counters["initial_h_value"] = benchmark::Counter(static_cast<double>(initial_h_value));
    state.counters["cost"] = benchmark::Counter(static_cast<double>(cost));
    state.counters["length"] = benchmark::Counter(static_cast<double>(length));
    state.counters["num_expanded"] = benchmark::Counter(static_cast<double>(num_expanded));
    state.counters["num_generated_successors"] = benchmark::Counter(static_cast<double>(num_generated_successors));
    state.counters["solved"] = benchmark::Counter(solved ? 1.0 : 0.0);
    state.counters["search_workers"] = 1;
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
        benchmark::RegisterBenchmark(benchmark_case.name + "/gbfs_lazy",
                                     [benchmark_case](benchmark::State& state) { benchmark_gbfs_lazy(state, benchmark_case); })
            ->UseRealTime();

    benchmark::RunSpecifiedBenchmarks();
    benchmark::Shutdown();
}
catch (const std::exception& error)
{
    std::cerr << error.what() << '\n';
    return 1;
}
