// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_RULE_SPLITTING_HPP_
#define TYR_DATALOG_RULE_SPLITTING_HPP_

#include "tyr/datalog/rule_mapping.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <cstddef>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{

struct RuleSplitting
{
    using Rule = urd::index<formalism::Rule<LiftedTag>>;

    /// Where a rule that replaces part of a split source rule binds the source rule's variables. Source rules share projection
    /// rules, so each use of one has its own origin.
    struct Origin
    {
        /// The position of each of the rule's variables among the source rule's variables.
        std::vector<ygg::uint_t> source_positions;
        /// The atoms of projections in the rule's body, with the origins of the projection rules that derive them.
        std::vector<std::pair<urd::index<formalism::Atom<LiftedTag, formalism::DerivedTag>>, Origin>> projections;
    };

    /// The main rules' origins, and the numbers of variables of their source rules.
    struct MainOrigin
    {
        size_t num_source_variables = 0;
        Origin origin;
    };

    /// The rules that replace each source rule: the main rules of a split one, each deriving some of its heads, without those that
    /// already replace another source rule, or the rule itself.
    urd::Store<urd::map<Rule, urd::Store<urd::sequence<Rule>>>> rules;
    /// The origin of every main rule of a split rule.
    urd::Store<urd::map<Rule, MainOrigin>> origins;
};

/// Writes the program into `repository`, a layer over the program's (adding only its new records), and splits its predicate rules to lower the number of
/// bindings that an evaluation enumerates. Rules with numeric constraints, or whose cost depends on their variables, are kept as they are.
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
/// leaves U(B), the number of bindings that satisfy S, an upper bound on N. Computing U takes the join of S, so it is estimated by E(B), which binds the
/// variables x_1, ..., x_n of B one by one:
///
///     E(B) = m_1(x_1) * ... * m_n(x_n)            x_k = the unbound variable with the smallest m_k
///     m_k(x) = the minimum over the positive literals l of S with x, and over i <= k, of d(x | l, {x_1, ..., x_(i-1)})
///     d(x | l, Y) = |l projected to (Y & V(l)) + {x}| / |l projected to Y & V(l)|
///
/// where d is the average number of objects that l leaves for x once Y is bound, and m_1 is at most the number of objects, and at most what the literals of
/// the source rule leave for x. E is neither an upper nor a lower bound on U: it takes the averages over the tuples of one literal, not over those of the join.
/// The objective is then
///
///     minimize  E(s) = the sum of E(B') over the rules (H' <- B') of s  over all splittings s of r.
///
/// Without static literals, E(B) = |objects|^|V(B)|. For a single group and many objects, the largest rule then dominates E(s), and an optimal splitting is one
/// whose largest rule has as few variables as possible: a tree decomposition of minimal width of the graph that connects the variables that occur in the same
/// literal, and those of the heads. Finding one is NP-hard in general.
///
/// It is defined for each source rule on its own. Afterwards, equal projection rules of different source rules become one, and so do equal main rules, which can
/// only lower the sum of E over the program.
///
/// Greedy choice. split_rules restricts the splittings, and does not search all of the remaining ones:
/// 1. It projects v only if P has a literal of M, V(R) is not a subset of V(P), and |K| <= 2.
/// 2. For each group, it projects the variable with the smallest |K| until there is none, which yields the bodies B = B_0, B_1, ..., B_n of the main rule and
///    P_1, ..., P_n of the projection rules. It keeps the first i that minimizes E(B_i) + E(P_1) + ... + E(P_i).
/// 3. It compares two partitions of H only: a single group, and a group for each set of variables of a head, without the heads that are preconditions (they
///    derive nothing) and with a group merged into another one whose main rule keeps all of its variables. It takes the second one if its E is lower.
///
/// Since step 2 includes i = 0, the result g satisfies
///
///     min over all s of E(s)  <=  E(g)  <=  E(r),
///
/// so that by the estimate splitting never makes a rule worse, but there is no bound on E(g) relative to the optimum. It can miss the optimum by the order of
/// the variables (2), the bound on |K| (1), and the partitions (3), and the optimum of E can differ from that of N by the estimate and by F.
formalism::ProgramView<LiftedTag> split_rules(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository, RuleSplitting& splitting);

}

#endif
