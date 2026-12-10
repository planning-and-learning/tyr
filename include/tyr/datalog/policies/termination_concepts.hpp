// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_POLICIES_TERMINATION_CONCEPTS_HPP_
#define TYR_DATALOG_POLICIES_TERMINATION_CONCEPTS_HPP_

#include "tyr/datalog/fact_sets.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"

#include <concepts>
#include <optional>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::datalog
{

/// The goal facts an evaluation adds beside a rule body's.
using AddedGoals = urd::Store<urd::sequence<formalism::PredicateRowKey<formalism::FluentTag>>>;

/// When an evaluation stops: set_goals() gives its goals (a rule body and added facts), should_terminate() whether to
/// stop now, goal() and added_goals() what it was given (none, where it keeps none), clear() forgets them.
template<typename T>
concept TerminationPolicyConcept = requires(T& p,
                                            const T& cp,
                                            formalism::RuleBodyView<GroundTag> goal,
                                            const AddedGoals& added_goals,
                                            const FactSets& fact_sets) {
    { p.set_goals(goal, added_goals) } -> std::same_as<void>;
    { cp.should_terminate(fact_sets) } -> std::same_as<bool>;
    { cp.goal() } -> std::same_as<std::optional<formalism::RuleBodyView<GroundTag>>>;
    { cp.added_goals() } -> std::same_as<const AddedGoals&>;
    { p.clear() } -> std::same_as<void>;
};

}

#endif
