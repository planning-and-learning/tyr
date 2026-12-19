// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_PROGRAMS_COMMON_HPP_
#define TYR_SRC_PLANNING_PROGRAMS_COMMON_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/rule_cost_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/programs/rpg.hpp"

#include <memory>
#include <optional>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/pack.hpp>
#include <utility>

namespace tyr::planning
{
extern urd::flat_string create_applicability_name(formalism::ActionVariantView<LiftedTag> action);

extern urd::flat_string create_triggered_name(formalism::ActionVariantView<LiftedTag> action, formalism::ConditionalEffectView<LiftedTag> cond_eff);

extern urd::flat_string create_applicability_name(formalism::AxiomView<LiftedTag> axiom);

/// The derived predicate that holds where the action (the axiom) is applicable, and its atom over the action's (the
/// axiom's) parameters, interned into the context's repository.
std::pair<formalism::PredicateView<formalism::DerivedTag>, bool>
create_applicability_predicate(formalism::ActionVariantView<LiftedTag> action, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context);
std::pair<formalism::AtomView<LiftedTag, formalism::DerivedTag>, bool>
create_applicability_atom(formalism::ActionVariantView<LiftedTag> action, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context);
std::pair<formalism::PredicateView<formalism::DerivedTag>, bool>
create_applicability_predicate(formalism::AxiomView<LiftedTag> axiom, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context);
std::pair<formalism::AtomView<LiftedTag, formalism::DerivedTag>, bool>
create_applicability_atom(formalism::AxiomView<LiftedTag> axiom, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context);

/// The predicates of the durative action `action`'s run (RunPredicates), of its arity, named "@running_" and "@ended_"
/// after it.
RunPredicates create_run_predicates(formalism::ActionVariantView<LiftedTag> action,
                                    formalism::GroundingContext<formalism::Builder, formalism::Repository>& context);

/// A layer over `parent`, which stays frozen from here on: the layer's deleter holds the parent, so each layer keeps
/// its chain alive (domain, task, program, transform layers, per-worker workspace).
formalism::RepositoryPtr layer_over(std::shared_ptr<const formalism::Repository> parent);

/// Lists the task's predicates (its derived ones too), functions, objects, static and fluent atoms and function term
/// values in `program`, as the task's records: a program is a layer over the task's repository. The lists are dense: each
/// record sits at the position of its index (a program never drops a predicate; unused ones have empty facts).
template<TaskKind Kind>
void translate_task_symbols(formalism::TaskView<Kind> task, urd::builder<formalism::Program<Kind>, formalism::Repository>& program);

/// The literal of an FDR fact's atom with the polarity, interned into the context's repository; none for a fact without
/// an atom (a variable's none value).
std::optional<formalism::LiteralView<GroundTag, formalism::FluentTag>>
create_fact_literal(formalism::FDRFactView<formalism::FluentTag> fact,
                    bool polarity,
                    formalism::GroundingContext<formalism::Builder, formalism::Repository>& context);

/// The cost of a rule: `constant`.
template<TaskKind Kind>
formalism::RuleCostView<Kind> constant_cost(ygg::float_t constant, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto cost = formalism::checkout<formalism::RuleCost<Kind>>(context.builder());
    cost->constant = constant;
    return context.destination().insert(*cost, context.builder()).first;
}

}

#endif
