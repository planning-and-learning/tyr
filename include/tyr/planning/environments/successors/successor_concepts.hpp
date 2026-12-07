// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_CONCEPTS_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_CONCEPTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/environments/successors/successor_builder.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/pack.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// A list of successors of environment E (builders only: stored nowhere).
template<EnvironmentTag E, TaskKind Kind>
using SuccessorList = urd::Store<urd::sequence<SuccessorBuilder<E, Kind>>>;

}

#endif
