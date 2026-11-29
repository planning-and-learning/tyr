// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/astar_eager.hpp"

#include "search_engine/astar_eager.hpp"
#include "search_engine/parallel.hpp"
#include "tyr/planning/environments/deterministic/algorithms/concepts.hpp"

namespace tyr::planning::astar_eager
{

template<TaskKind Kind>
SearchResult<Kind> find_solution(Environment<DeterministicTag, Kind>& environment, Heuristic<Kind>& heuristic, const Options<Kind>& options)
{ return planning::detail::find_solution<planning::detail::EagerAStarPolicy>(environment, heuristic, options, "astar_eager"); }

template SearchResult<LiftedTag> find_solution<LiftedTag>(Environment<DeterministicTag, LiftedTag>&, Heuristic<LiftedTag>&, const Options<LiftedTag>&);
template SearchResult<GroundTag> find_solution<GroundTag>(Environment<DeterministicTag, GroundTag>&, Heuristic<GroundTag>&, const Options<GroundTag>&);

static_assert(SolverConcept<Solver<LiftedTag>, LiftedTag>);
static_assert(SolverConcept<Solver<GroundTag>, GroundTag>);

}
