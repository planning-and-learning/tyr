// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "search_cli.hpp"

#include <tyr/planning/environments/deterministic/algorithms/astar_eager.hpp>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager/event_handler.hpp>

int main(int argc, char** argv)
try
{
    using namespace tyr;

    auto program = argparse::ArgumentParser("AStar eager search.");
    cli::add_common_arguments(program);
    program.add_argument("--max-time").scan<'u', uint64_t>().help("The search time limit in seconds; the search then stops with OUT_OF_TIME.");
    program.add_argument("--parallel-search-mode")
        .default_value(std::string("synchronous"))
        .choices("synchronous", "asynchronous")
        .help("The coordination mode used by parallel A* search.");

    return cli::run(
        argc,
        argv,
        program,
        [&] { std::cout << "[INPUT] Parallel search mode: " << program.get<std::string>("--parallel-search-mode") << '\n'; },
        [&]<TaskKind Kind>(cli::Search<Kind>& search)
        {
            const auto arguments = cli::Arguments(program);
            auto options = planning::astar_eager::Options<Kind>();
            cli::set_common_options(options, arguments);
            options.event_handler = planning::astar_eager::DefaultEventHandler<Kind>::create(arguments.verbosity);
            if (const auto max_time = program.present<uint64_t>("--max-time"))
                options.search_budget.max_time = std::chrono::seconds(*max_time);
            options.parallel_search_mode = program.get<std::string>("--parallel-search-mode") == "synchronous" ?
                                               planning::astar_eager::ParallelSearchMode::SYNCHRONOUS :
                                               planning::astar_eager::ParallelSearchMode::ASYNCHRONOUS;
            auto environment =
                planning::Environment<tyr::DeterministicTag, Kind>(search.successor_generator, search.state_repository, search.axiom_evaluator, search.monitors);
            return planning::astar_eager::find_solution(environment, *search.heuristic, options);
        },
        false);
}
catch (const std::exception& err)
{
    std::cerr << err.what() << "\n";
    return 1;
}
