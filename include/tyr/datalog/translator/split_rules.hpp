// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_TRANSLATOR_SPLIT_RULES_HPP_
#define TYR_DATALOG_TRANSLATOR_SPLIT_RULES_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::datalog
{

/// The rules that replace a source rule, over all of its variables: renumber_variables gives them their own.
struct RuleSplit
{
    /// The source rule itself if there are no projections.
    urd::Store<urd::sequence<formalism::RuleView<LiftedTag>>> main_rules;
    urd::Store<urd::sequence<formalism::RuleView<LiftedTag>>> projections;
};

/// Splits the program's predicate rules to lower the number of bindings that an evaluation enumerates, and returns one split for each of its rules, in their
/// order. `repository` is a layer over the program's, which also gets the rules that are tried but not chosen. Rules with numeric constraints, or whose cost
/// depends on their variables, are kept as they are.
///
/// Splittings. Let r = (H <- B, cost c) be a rule with heads H and body B = S + M, the static literals S and the others M, and V(X) the variables of X.
/// Projecting a variable v not in V(H) replaces r by a projection rule and a rest, for a new predicate p:
///
///     p(K) <- P,  cost 0        P = the literals of B with v, and the literals of S whose variables all occur in those
///     H <- R + {p(K)},  cost c  R = B \ P,   K = V(P) & (V(H) | V(R))
///
/// A splitting of r partitions H into groups, and projects a sequence of variables from (H_g <- B, cost c) for each group H_g. It results in a set of rules:
/// one main rule for each group, and the projection rules, equal ones once. Every splitting is sound:
/// - The minimal sum and max costs of every atom stay the same: the variables of P outside K occur neither in R nor in H, so that for each binding of K the
///   cheapest instance of P does not depend on the rest, and each literal of M is in exactly one of P and R.
/// - The witness of a main rule and those of its projections together bind every variable of r, to an instance whose preconditions all hold.
/// Hence the choice of a splitting affects only the time of an evaluation.
///
/// Objective. An evaluation that derives the facts F enumerates N(r', F) bindings of each rule r', those whose body holds in F. The optimal splitting for F
/// minimizes the sum of N(r', F) over its rules r'. F differs from state to state, but the splitting is chosen once, so all of M is assumed to hold. This
/// leaves U(B), the number of bindings that satisfy S, an upper bound on N. Computing U takes the join of S, so it is estimated by E(B), the cardinality
/// estimate from average degrees (src/formalism/analysis/cardinality.hpp) over the positive literals of S. E is neither an upper nor a lower bound on U.
/// The objective is then
///
///     minimize  E(s) = the sum of E(B') over the rules (H' <- B') of s  over all splittings s of r.
///
/// Without static literals, E(B) = |objects|^|V(B)|. For a single group and many objects, the largest rule then dominates E(s), and an optimal splitting is one
/// whose largest rule has as few variables as possible: a tree decomposition of minimal width of the graph that connects the variables that occur in the same
/// literal, and those of the heads. Finding one is NP-hard in general, so the choice is greedy: E(s) <= E(r), but s need not be optimal.
///
/// Requires that the terms of each positive static literal with variables are different variables, as decompose_static_literals ensures.
[[nodiscard]] urd::Store<urd::sequence<RuleSplit>> split_rules(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository);

}

#endif
