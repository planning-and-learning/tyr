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
    program.add_argument("--max-time").scan<'u', uint64_t>().help("The search time limit in seconds; the search then stops with OUT_OF_TIME.");
    program.add_argument("--disable-preferred-actions").default_value(false).implicit_value(true).help("Disable preferred action queues.");

    return cli::run(
        argc,
        argv,
        program,
        [&] { std::cout << "[INPUT] Use preferred actions: " << !program.get<bool>("--disable-preferred-actions") << '\n'; },
        [&]<TaskKind Kind>(cli::Search<Kind>& search)
        {
            const auto arguments = cli::Arguments(program);
            auto options = planning::gbfs_lazy::Options<Kind>();
            cli::set_common_options(options, arguments);
            options.event_handler = planning::gbfs_lazy::DefaultEventHandler<Kind>::create(arguments.verbosity);
            if (const auto max_time = program.present<uint64_t>("--max-time"))
                options.search_budget.max_time = std::chrono::seconds(*max_time);
            options.use_preferred_actions = !program.get<bool>("--disable-preferred-actions");
            auto environment =
                planning::Environment<tyr::DeterministicTag, Kind>(search.successor_generator, search.state_repository, search.axiom_evaluator, search.monitors);
            return planning::gbfs_lazy::find_solution(environment, *search.heuristic, options);
        },
        true);
}
catch (const std::exception& err)
{
    std::cerr << err.what() << "\n";
    return 1;
}
