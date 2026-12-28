// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "search_cli.hpp"

#include <limits>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager.hpp>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager/event_handler.hpp>

int main(int argc, char** argv)
try
{
    using namespace tyr;

    auto program = argparse::ArgumentParser("AStar eager search.");
    cli::add_common_arguments(program);
    cli::add_heuristic_search_arguments(program);
    program.add_argument("--layer-synchronization")
        .default_value(std::string("barrier"))
        .choices("barrier", "none")
        .help("Whether parallel A* workers wait for each other before expanding the next f-layer.");
    program.add_argument("--weight").default_value(double { 1 }).scan<'g', double>().help("The weight w >= 1 of the heuristic in f = g + w * h.");
    program.add_argument("--cost-bound")
        .default_value(std::numeric_limits<double>::infinity())
        .scan<'g', double>()
        .help("Search only for plans that cost less.");

    return cli::run(
        argc,
        argv,
        program,
        [&]
        {
            fmt::print(std::cout, "{}\n", cli::HeuristicSearchArguments(program));
            fmt::print(std::cout, "[INPUT] Layer synchronization: {}\n", program.get<std::string>("--layer-synchronization"));
            fmt::print(std::cout, "[INPUT] Weight: {}\n", program.get<double>("--weight"));
            fmt::print(std::cout, "[INPUT] Cost bound: {}\n", program.get<double>("--cost-bound"));
        },
        [&]<TaskKind Kind>(cli::Search<Kind>& search, const cli::Arguments& arguments)
        {
            const auto heuristic_arguments = cli::HeuristicSearchArguments(program);
            search.heuristic = cli::make_heuristic(heuristic_arguments, search);
            auto options = planning::astar_eager::Options<Kind>();
            cli::set_common_options(options, arguments);
            options.cost_mode = heuristic_arguments.search_cost_mode;
            options.event_handler = planning::astar_eager::DefaultEventHandler<Kind>::create(arguments.verbosity);
            options.layer_synchronization = program.get<std::string>("--layer-synchronization") == "barrier" ?
                                                planning::astar_eager::LayerSynchronization::BARRIER :
                                                planning::astar_eager::LayerSynchronization::NONE;
            options.weight = program.get<double>("--weight");
            options.cost_bound = program.get<double>("--cost-bound");
            auto environment = planning::Environment<tyr::DeterministicTag, Kind>(search.successor_generator, search.state_repository, search.axiom_evaluator);
            return planning::astar_eager::find_solution(environment, *search.heuristic, options);
        });
}
catch (const std::exception& err)
{
    std::cerr << err.what() << "\n";
    return 1;
}
