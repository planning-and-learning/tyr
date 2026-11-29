// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/brfs.hpp"

#include "search_engine/brfs.hpp"
#include "search_engine/parallel.hpp"
#include "tyr/planning/environments/deterministic/algorithms/concepts.hpp"
#include "tyr/planning/heuristics/blind.hpp"

namespace tyr::planning::brfs
{
template<TaskKind Kind>
SearchResult<Kind> find_solution(Environment<DeterministicTag, Kind>& environment, const Options<Kind>& options)
{
    static_assert(Options<Kind>::cost_mode == CostMode::UNIT);

    auto heuristic = BlindHeuristic<Kind> {};
    return detail::find_solution<detail::BreadthFirstPolicy>(environment, heuristic, options, "brfs");
}

template SearchResult<LiftedTag> find_solution<LiftedTag>(Environment<DeterministicTag, LiftedTag>&, const Options<LiftedTag>&);
template SearchResult<GroundTag> find_solution<GroundTag>(Environment<DeterministicTag, GroundTag>&, const Options<GroundTag>&);

static_assert(SolverConcept<Solver<LiftedTag>, LiftedTag>);
static_assert(SolverConcept<Solver<GroundTag>, GroundTag>);

}
