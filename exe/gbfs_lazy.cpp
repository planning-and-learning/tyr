// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "search_cli.hpp"

#include <tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp>
#include <tyr/planning/environments/deterministic/algorithms/gbfs_lazy/event_handler.hpp>

int main(int argc, char** argv)
try
{
    using namespace tyr;

    auto program = argparse::ArgumentParser("Lazy GBFS search.");
    cli::add_common_arguments(program);
    cli::add_heuristic_search_arguments(program);
    program.add_argument("--disable-preferred-actions").default_value(false).implicit_value(true).help("Disable preferred action queues.");

    return cli::run(
        argc,
        argv,
        program,
        [&]
        {
            fmt::print(std::cout, "{}\n", cli::HeuristicSearchArguments(program));
            fmt::print(std::cout, "[INPUT] Use preferred actions: {:d}\n", !program.get<bool>("--disable-preferred-actions"));
        },
        [&]<TaskKind Kind>(cli::Search<Kind>& search, const cli::Arguments& arguments)
        {
            const auto heuristic_arguments = cli::HeuristicSearchArguments(program);
            search.heuristic = cli::make_heuristic(heuristic_arguments, search);
            auto options = planning::gbfs_lazy::Options<Kind>();
            cli::set_common_options(options, arguments);
            options.cost_mode = heuristic_arguments.search_cost_mode;
            options.event_handler = planning::gbfs_lazy::DefaultEventHandler<Kind>::create(arguments.verbosity);
            options.use_preferred_actions = !program.get<bool>("--disable-preferred-actions");
            auto environment = planning::Environment<tyr::DeterministicTag, Kind>(search.successor_generator, search.state_repository, search.axiom_evaluator);
            return planning::gbfs_lazy::find_solution(environment, *search.heuristic, options);
        });
}
catch (const std::exception& err)
{
    std::cerr << err.what() << "\n";
    return 1;
}
