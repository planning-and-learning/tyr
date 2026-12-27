// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "search_cli.hpp"

#include <tyr/planning/environments/deterministic/algorithms/brfs.hpp>
#include <tyr/planning/environments/deterministic/algorithms/brfs/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw/event_handler.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw/utils.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw/event_handler.hpp>
#include <yggdrasil/core/config.hpp>

int main(int argc, char** argv)
try
{
    using namespace tyr;

    auto program = argparse::ArgumentParser("Serialized iterated width search.");
    cli::add_common_arguments(program);
    program.add_argument("--max-arity")
        .default_value(static_cast<ygg::uint_t>(planning::iw::MaxArity))
        .scan<'u', ygg::uint_t>()
        .help(fmt::format("The largest novelty arity to search with, at most {}.", planning::iw::MaxArity));
    program.add_argument("--max-num-states").scan<'u', ygg::uint_t>().help("The number of states each worker may register in the search of one arity.");
    program.add_argument("--max-num-subsearches").scan<'u', ygg::uint_t>().help("The number of IW searches in a row. Defaults to no limit.");

    return cli::run(
        argc,
        argv,
        program,
        [&]
        {
            fmt::print(std::cout, "[INPUT] Max arity: {}\n", program.get<ygg::uint_t>("--max-arity"));
            fmt::print(std::cout, "[INPUT] Max num states: {}\n", cli::or_none(program.present<ygg::uint_t>("--max-num-states")));
            fmt::print(std::cout, "[INPUT] Max num subsearches: {}\n", cli::or_none(program.present<ygg::uint_t>("--max-num-subsearches")));
        },
        [&]<TaskKind Kind>(cli::Search<Kind>& search, const cli::Arguments& arguments)
        {
            auto brfs_options = planning::brfs::Options<Kind>();
            cli::set_common_options(brfs_options, arguments);
            brfs_options.event_handler = planning::brfs::DefaultEventHandler<Kind>::create(cli::nested_verbosity(arguments, 2));
            auto brfs_solver = planning::brfs::Solver<Kind>(
                std::make_shared<planning::Environment<DeterministicTag, Kind>>(search.successor_generator, search.state_repository, search.axiom_evaluator),
                std::move(brfs_options));

            auto iw_options = planning::iw::Options<Kind>();
            iw_options.event_handler = planning::iw::DefaultEventHandler<Kind>::create(cli::nested_verbosity(arguments, 1));
            iw_options.search_budget = cli::search_budget(arguments);
            iw_options.search_budget.max_num_states = program.present<ygg::uint_t>("--max-num-states");
            iw_options.random_seed = arguments.random_seed;
            iw_options.shuffle_successors = arguments.shuffle_successors;
            auto iw_solver = planning::iw::Solver<Kind>(std::move(brfs_solver), program.get<ygg::uint_t>("--max-arity"), std::move(iw_options));

            auto options = planning::siw::Options<Kind>();
            options.event_handler = planning::siw::DefaultEventHandler<Kind>::create(arguments.verbosity);
            if (const auto max_num_subsearches = program.present<ygg::uint_t>("--max-num-subsearches"))
                options.max_num_subsearches = *max_num_subsearches;
            return planning::siw::find_solution(iw_solver, options);
        });
}
catch (const std::exception& err)
{
    std::cerr << err.what() << "\n";
    return 1;
}
