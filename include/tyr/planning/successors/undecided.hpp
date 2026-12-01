// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_UNDECIDED_HPP_
#define TYR_PLANNING_SUCCESSORS_UNDECIDED_HPP_

#include "tyr/planning/declarations.hpp"

#include <variant>

namespace tyr::planning
{

/// What evaluation does with a comparison its numbers do not decide (it reads a value that depends on a duration not
/// fixed yet), as the evaluated condition asks it; a state context carries it with its scope (StateContext::with_symbolic).

/// Commits it as a constraint of the successor: a condition or duration constraint the happening requires, which holds
/// where some schedule meets it.
struct Commit
{
};

/// Takes it as holding: the state records it already (an over-all condition its happenings committed).
struct Assume
{
};

/// Decides it as the transition's case says (`cases`), its side committed: whether it holds is a choice of the schedule
/// (a conditional effect's condition, an axiom's), each side a case of the transition.
struct Split
{
    SymbolicCasesBuilder* cases;
};

using Undecided = std::variant<Commit, Assume, Split>;

}

#endif
