// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/lifted/ground.hpp"

#include "../common.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <optional>
#include <urd/elements/clone.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{
/**
 * Assume each pre and eff is a set of literals
 *
 * Action = [pre, [<c1_pre,c1_eff>,...,cn_pre,cn_eff>]]
 * App_pre :- pre
 * App_c1_pre :- App_pre and ci_pre    forall i=1,...,n
 * e :- App_ci_pre                     forall i=1,...,n forall e in ci_eff
 */

void append_from_condition(formalism::ConjunctiveConditionView<LiftedTag> cond,
                           urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& conj_cond)
{
    // Keep negated static atoms because they are monotonic
    for (const auto literal : cond.template literals<formalism::StaticTag>())
        urd::append(conj_cond.static_literals, literal);
    for (const auto literal : cond.template literals<formalism::FluentTag>())
        if (literal.polarity())
            urd::append(conj_cond.fluent_literals, literal);

    for (const auto literal : cond.template literals<formalism::DerivedTag>())
        if (literal.polarity())
            urd::append(conj_cond.derived_literals, literal);
};

auto create_applicability_literal(formalism::ActionVariantView<LiftedTag> action,
                                  formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto literal = formalism::checkout<formalism::Literal<LiftedTag, formalism::DerivedTag>>(context.builder());

    literal->polarity = true;
    literal->atom = create_applicability_atom(action, context).first;

    return context.destination().insert(*literal, context.builder());
}

auto create_applicability_rule(formalism::ActionVariantView<LiftedTag> action, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(context.builder());
    rule->cost = constant_cost<LiftedTag>(0, context);

    auto conj_cond = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(context.builder());

    for (const auto variable : formalism::variables_of(action))
        urd::append(conj_cond->variables, variable);
    append_from_condition(formalism::condition_of(action), *conj_cond);

    const auto new_conj_cond = context.destination().insert(*conj_cond, context.builder()).first;

    for (const auto variable : new_conj_cond.variables())
        urd::append(rule->variables, variable);
    rule->body = new_conj_cond;
    urd::append(rule->derived_heads, create_applicability_atom(action, context).first);

    return context.destination().insert(*rule, context.builder());
}

auto create_applicability_literal(formalism::AxiomView<LiftedTag> axiom, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto literal = formalism::checkout<formalism::Literal<LiftedTag, formalism::DerivedTag>>(context.builder());

    literal->polarity = true;
    literal->atom = create_applicability_atom(axiom, context).first;

    return context.destination().insert(*literal, context.builder());
}

auto create_applicability_rule(formalism::AxiomView<LiftedTag> axiom, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(context.builder());
    rule->cost = constant_cost<LiftedTag>(0, context);

    auto conj_cond = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(context.builder());

    for (const auto variable : axiom.variables())
        urd::append(conj_cond->variables, variable);
    append_from_condition(axiom.body(), *conj_cond);

    const auto new_conj_cond = context.destination().insert(*conj_cond, context.builder()).first;

    for (const auto variable : new_conj_cond.variables())
        urd::append(rule->variables, variable);
    rule->body = new_conj_cond;
    urd::append(rule->derived_heads, create_applicability_atom(axiom, context).first);

    return context.destination().insert(*rule, context.builder());
}

/// The rule that derives the add atoms of a conditional effect and, given its effect predicate, the atoms for which it fires.
auto create_ground_cond_effect_rule(formalism::ActionVariantView<LiftedTag> action,
                                    formalism::ConditionalEffectView<LiftedTag> cond_eff,
                                    std::optional<formalism::PredicateView<formalism::DerivedTag>> effect_predicate,
                                    formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(context.builder());
    rule->cost = constant_cost<LiftedTag>(0, context);

    auto conj_cond = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(context.builder());

    for (const auto variable : formalism::variables_of(action))
        urd::append(conj_cond->variables, variable);
    for (const auto literal : formalism::condition_of(action).literals<formalism::StaticTag>())
        urd::append(conj_cond->static_literals, literal);
    urd::append(conj_cond->derived_literals, create_applicability_literal(action, context).first);

    for (const auto variable : cond_eff.variables())
        urd::append(conj_cond->variables, variable);
    append_from_condition(cond_eff.condition(), *conj_cond);

    const auto new_conj_cond = context.destination().insert(*conj_cond, context.builder()).first;

    for (const auto variable : new_conj_cond.variables())
        urd::append(rule->variables, variable);
    rule->body = new_conj_cond;
    for (const auto literal : cond_eff.effect().literals())
        if (literal.polarity())  /// ignore delete effects
            urd::append(rule->fluent_heads, literal.atom());
    if (effect_predicate)
    {
        auto effect_parameters = formalism::checkout<formalism::Parameters>(context.builder());
        effect_parameters->variables = rule->variables;
        auto effect_atom = formalism::checkout<formalism::Atom<LiftedTag, formalism::DerivedTag>>(context.builder());
        effect_atom->parameters = context.destination().insert(*effect_parameters, context.builder()).first;
        effect_atom->predicate = *effect_predicate;
        for (ygg::uint_t i = 0; i < effect_predicate->arity(); ++i)
            urd::assign(effect_atom->terms.emplace_back(), formalism::Term(formalism::ParameterPosition(i)));
        urd::append(rule->derived_heads, context.destination().insert(*effect_atom, context.builder()).first);
    }

    return context.destination().insert(*rule, context.builder());
}

auto create_effect_rule(formalism::AxiomView<LiftedTag> axiom,
                        formalism::AtomView<LiftedTag, formalism::DerivedTag> effect,
                        formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(context.builder());
    rule->cost = constant_cost<LiftedTag>(0, context);

    auto conj_cond = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(context.builder());

    for (const auto variable : axiom.variables())
        urd::append(conj_cond->variables, variable);
    for (const auto literal : axiom.body().literals<formalism::StaticTag>())
        urd::append(conj_cond->static_literals, literal);
    urd::append(conj_cond->derived_literals, create_applicability_literal(axiom, context).first);

    const auto new_conj_cond = context.destination().insert(*conj_cond, context.builder()).first;

    for (const auto variable : new_conj_cond.variables())
        urd::append(rule->variables, variable);
    rule->body = new_conj_cond;
    urd::append(rule->derived_heads, effect);

    return context.destination().insert(*rule, context.builder());
}

void translate_action_to_ground_rules(formalism::ActionVariantView<LiftedTag> action,
                                      urd::builder<formalism::Program<LiftedTag>, formalism::Repository>& program,
                                      formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                                      AppPredicateToActionMapping& predicate_to_actions,
                                      ConditionalEffectToPredicateMapping& effect_to_predicate)
{
    const auto applicability_predicate = create_applicability_predicate(action, context).first;

    [[maybe_unused]] const auto [it, inserted] = predicate_to_actions.emplace(applicability_predicate, action);
    assert(inserted);

    urd::append(program.derived_predicates, applicability_predicate);

    const auto applicability_rule = create_applicability_rule(action, context).first;

    urd::append(program.rules, applicability_rule);

    // Every flat effect the action may apply, those of every outcome of its choices too (reachability over all outcomes),
    // each once: outcomes may share an effect.
    auto seen = urd::Store<urd::set<formalism::ConditionalEffectView<LiftedTag>>> {};
    const auto visit_effect = [&](formalism::ConditionalEffectView<LiftedTag> cond_eff)
    {
        if (!seen.insert(cond_eff).second)
            return;
        auto effect_predicate = std::optional<formalism::PredicateView<formalism::DerivedTag>> {};
        if (!cond_eff.is_unconditional())
        {
            auto predicate = formalism::checkout<formalism::Predicate<formalism::DerivedTag>>(context.builder());
            predicate->name = create_triggered_name(action, cond_eff);
            predicate->arity = action.arity() + cond_eff.arity();
            effect_predicate = context.destination().insert(*predicate, context.builder()).first;
            urd::append(program.derived_predicates, *effect_predicate);
        }
        if (!effect_predicate && std::ranges::none_of(cond_eff.effect().literals(), [](const auto literal) { return literal.polarity(); }))
            return;

        urd::append(program.rules, create_ground_cond_effect_rule(action, cond_eff, effect_predicate, context).first);
        if (effect_predicate)
            effect_to_predicate.emplace(std::pair(action, cond_eff), *effect_predicate);
    };
    formalism::for_each_effect(action, [&](auto effect, formalism::OutcomePath /*path*/) { visit_effect(effect); });
}

void translate_axiom_to_delete_free_axiom_rules(formalism::AxiomView<LiftedTag> axiom,
                                                urd::builder<formalism::Program<LiftedTag>, formalism::Repository>& program,
                                                formalism::GroundingContext<formalism::Builder, formalism::Repository>& context,
                                                GroundTaskProgram::AppPredicateToAxiomMapping& predicate_to_axioms)
{
    const auto applicability_predicate = create_applicability_predicate(axiom, context).first;

    urd::append(program.derived_predicates, applicability_predicate);

    predicate_to_axioms[applicability_predicate].push_back(axiom);

    const auto applicability_rule = create_applicability_rule(axiom, context).first;

    urd::append(program.rules, applicability_rule);

    urd::append(program.rules, create_effect_rule(axiom, axiom.head(), context).first);
}

auto create_ground_program(formalism::TaskView<LiftedTag> task,
                           AppPredicateToActionMapping& predicate_to_actions,
                           GroundTaskProgram::AppPredicateToAxiomMapping& predicate_to_axioms,
                           ConditionalEffectToPredicateMapping& effect_to_predicate,
                           formalism::Repository& destination)
{
    auto builder = formalism::Builder();
    auto context = formalism::GroundingContext(builder, destination);
    auto program = formalism::checkout<formalism::Program<LiftedTag>>(builder);

    translate_task_symbols(task, *program);

    for (const auto action : task.domain().actions())
        translate_action_to_ground_rules(action, *program, context, predicate_to_actions, effect_to_predicate);

    for (const auto axiom : task.domain().axioms())
        translate_axiom_to_delete_free_axiom_rules(axiom, *program, context, predicate_to_axioms);

    for (const auto axiom : task.axioms())
        translate_axiom_to_delete_free_axiom_rules(axiom, *program, context, predicate_to_axioms);

    return destination.insert(*program, builder).first;
}

static auto create_ground_datalog_program(const formalism::PlanningTask<LiftedTag>& planning_task,
                                          AppPredicateToActionMapping& predicate_to_actions,
                                          GroundTaskProgram::AppPredicateToAxiomMapping& predicate_to_axioms,
                                          ConditionalEffectToPredicateMapping& effect_to_predicate)
{
    const auto task = planning_task.task();
    auto repository = layer_over(planning_task.repository());
    auto program = create_ground_program(task, predicate_to_actions, predicate_to_axioms, effect_to_predicate, *repository);
    return datalog::Program<LiftedTag>(program, std::move(repository));
}

}

GroundTaskProgram::GroundTaskProgram(const formalism::PlanningTask<LiftedTag>& task) :
    m_predicate_to_actions(),
    m_predicate_to_axioms(),
    m_conditional_effect_to_predicate(),
    m_datalog_program(create_ground_datalog_program(task, m_predicate_to_actions, m_predicate_to_axioms, m_conditional_effect_to_predicate))
{
    // std::cout << m_datalog_program.program() << std::endl;
}

const AppPredicateToActionMapping& GroundTaskProgram::predicate_to_action_mapping() const noexcept { return m_predicate_to_actions; }

const GroundTaskProgram::AppPredicateToAxiomMapping& GroundTaskProgram::predicate_to_axiom_mapping() const noexcept { return m_predicate_to_axioms; }

const ConditionalEffectToPredicateMapping& GroundTaskProgram::conditional_effect_to_predicate_mapping() const noexcept
{ return m_conditional_effect_to_predicate; }

datalog::Program<LiftedTag>& GroundTaskProgram::datalog_program() noexcept { return m_datalog_program; }

const datalog::Program<LiftedTag>& GroundTaskProgram::datalog_program() const noexcept { return m_datalog_program; }

const datalog::ConstProgramWorkspace<LiftedTag>& GroundTaskProgram::const_program_workspace() const noexcept
{ return m_datalog_program.const_program_workspace(); }

}
