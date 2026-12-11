// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_QUERIES_HPP_
#define TYR_FORMALISM_PLANNING_QUERIES_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <cstddef>
#include <ranges>
#include <urd/elements/child.hpp>

namespace tyr::formalism
{

/// The action schema a lifted binding names: an interned row's relation, or a borrowed binding's (a builder's), which is
/// the interned schema it was staged with (std::bad_variant_access where it is not interned).
template<ActionRowViewConcept Binding>
ActionVariantView<LiftedTag> action_of(Binding binding)
{ return urd::interned_view(binding.relation()); }

/// The actions of a task: a ground task's ground actions, a lifted task's domain's actions.
inline auto actions_of(TaskView<GroundTag> task) { return task.ground_actions(); }

inline auto actions_of(TaskView<LiftedTag> task) { return task.domain().actions(); }

/// The number of the task's derived predicates: a program's own follow them (dense indices).
template<TaskKind Kind>
std::size_t num_task_derived_predicates(TaskView<Kind> task)
{ return task.domain().template predicates<DerivedTag>().size() + task.derived_predicates().size(); }

/// The positive fluent facts of a condition: a ground one's positive FDR facts, a lifted one's positive fluent literals.
inline auto positive_facts(ConjunctiveConditionView<GroundTag> condition) { return condition.template facts<PositiveTag>(); }

inline auto positive_facts(ConjunctiveConditionView<LiftedTag> condition)
{
    return condition.template literals<FluentTag>() | std::views::filter([](const auto literal) { return literal.polarity(); });
}

/// Whether a condition reads nothing of the state: static literals at most.
inline bool reads_no_state(ConjunctiveConditionView<GroundTag> condition)
{
    return condition.template facts<PositiveTag>().empty() && condition.template facts<NegativeTag>().empty()
           && condition.template literals<DerivedTag>().empty() && condition.numeric_constraints().empty();
}

inline bool reads_no_state(ConjunctiveConditionView<LiftedTag> condition)
{ return condition.template literals<FluentTag>().empty() && condition.template literals<DerivedTag>().empty() && condition.numeric_constraints().empty(); }

}  // namespace tyr::formalism

#endif
