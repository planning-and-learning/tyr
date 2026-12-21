// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp"

#include "search_engine/gbfs_lazy.hpp"
#include "search_engine/parallel.hpp"
#include "tyr/planning/environments/deterministic/algorithms/concepts.hpp"


namespace tyr::planning::gbfs_lazy
{

template<TaskKind Kind>
SearchResult<Kind> find_solution(Environment<DeterministicTag, Kind>& environment, Heuristic<Kind>& heuristic, const Options<Kind>& options)
{
    return planning::detail::find_solution<planning::detail::LazyGBFSPolicy>(environment, heuristic, options, "gbfs_lazy");
}

template SearchResult<LiftedTag> find_solution<LiftedTag>(Environment<DeterministicTag, LiftedTag>&, Heuristic<LiftedTag>&, const Options<LiftedTag>&);
template SearchResult<GroundTag> find_solution<GroundTag>(Environment<DeterministicTag, GroundTag>&, Heuristic<GroundTag>&, const Options<GroundTag>&);

static_assert(SolverConcept<Solver<LiftedTag>, LiftedTag>);
static_assert(SolverConcept<Solver<GroundTag>, GroundTag>);

}
