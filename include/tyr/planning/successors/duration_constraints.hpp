// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_DURATION_CONSTRAINTS_HPP_
#define TYR_PLANNING_SUCCESSORS_DURATION_CONSTRAINTS_HPP_

#include "tyr/planning/states/timeline_builder.hpp"

#include <cstdint>
#include <optional>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

class Z3Solver;
struct ScheduleProgram;

/// Folds the constraints of `parts` that read at most one duration linearly into its temporal network (a duration's
/// bounds, an open action's or the network's between its start and end: exact) and drops those decided; false if that
/// makes `parts` inconsistent. What remains (nonlinear, or over several durations) is the solver's.
[[nodiscard]] bool fold_symbolic_constraints(TimelineBuilder& parts);

/// Moves the pending part of total-cost of `parts` into `total_cost` (the accumulator of the successor whose timeline it
/// is) where the durations fixed since (by their bounds, or the network's) make it a number.
void settle_pending_total_cost(TimelineBuilder& parts, ygg::float_t& total_cost);

/// The value of the node `node` of `parts` (a state's temporal part) where the durations it reads are fixed.
[[nodiscard]] std::optional<ygg::float_t> number_of(const TimelineBuilder& parts, SymbolicNodePosition node);

/// Values of the symbolic values of `parts` (by position in parts.values) at one schedule meeting it: each duration
/// within its bounds where its constraints folded into them, the solver's model where constraints are left. A state
/// whose constraints decide every comparison over its values (an axiom's: SymbolicMode::SPLIT) gives every comparison
/// its side at it. None where no schedule meets it.
[[nodiscard]] std::optional<std::vector<ygg::float_t>> symbolic_witness(const TimelineBuilder& parts, Z3Solver& solver, ScheduleProgram& program);

}

#endif
