// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SERIALIZED_CONCEPTS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SERIALIZED_CONCEPTS_HPP_

#include "tyr/planning/environments/deterministic/algorithms/concepts.hpp"

#include <concepts>

namespace tyr::planning::serialized
{

template<typename T, typename Kind>
concept SerializedSolverConcept = SolverConcept<T, Kind> && std::copy_constructible<T> && requires(T& solver) {
    { solver.options() } -> SolverOptionsConcept<Kind>;
    { *solver.environment() } -> std::same_as<Environment<DeterministicTag, Kind>&>;
};

}

#endif
