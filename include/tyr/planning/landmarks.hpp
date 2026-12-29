// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_LANDMARKS_HPP_
#define TYR_PLANNING_LANDMARKS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/literal_data.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"

#include <optional>
#include <urd/repr/graphs/csr_graph.hpp>
#include <urd/store.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// A literal that holds at some point of every plan.
using FactLandmark = std::variant<formalism::LiteralView<GroundTag, formalism::FluentTag>, formalism::LiteralView<GroundTag, formalism::DerivedTag>>;

/// The fact landmarks, and an edge from A to B where A holds directly before B first does (a greedy-necessary order), or, for a
/// derived B, when it first does.
using FactLandmarkGraph = urd::Store<urd::graph<ygg::uint_t, std::monostate, FactLandmark>, urd::frozen, urd::bidirectional>;

/// The fact landmarks of the plans from `state` to `goal` (none: the task's); none (nullopt) if the goal is unreachable even in the delete
/// relaxation.
///
/// They are all the fact landmarks of the relaxation that the heuristics use, and hence landmarks of the task, whose plans solve
/// the relaxation. It takes numeric conditions to hold. With positive_normal_form (ground tasks only) it keeps negated and derived
/// conditions; without, it takes these to hold too, and all landmarks are atoms of fluent predicates. The literals of `state` that
/// every plan needs are among them. A ground task can have more than its lifted one: its invariants remove actions that are never
/// applicable.
///
/// The landmarks LM(p) of a fact p are the greatest solution of (Keyder, Richter & Helmert, ECAI 2010; Zhu & Givan, 2003)
///
///     LM(p) = {p}                                                        if p is true in `state`,
///     LM(p) = {p} + the intersection over the achievers a of p
///                   of the union over the preconditions q of a of LM(q)  otherwise.
///
/// The edges into p come from what all achievers a of p with p in no LM(q) have as preconditions: the others cannot be the first.
///
/// The achievers are the rule instances that the evaluation of the relaxed program records. For a lifted task, this
/// enumerates only the instances of the split rules (datalog/translator/split_rules.hpp): projecting variables does not change the
/// solution, since the union with the landmarks of the other preconditions distributes over the intersection.
template<TaskKind Kind>
[[nodiscard]] std::optional<FactLandmarkGraph> compute_fact_landmarks(TaskPtr<Kind> task,
                                                                      const ExtendedStateBuilderView<Kind>& state,
                                                                      bool positive_normal_form = default_positive_normal_form<Kind>,
                                                                      std::optional<formalism::ConjunctiveConditionView<GroundTag>> goal = std::nullopt);
}

#endif
