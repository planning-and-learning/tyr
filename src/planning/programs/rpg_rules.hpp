// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_PROGRAMS_RPG_RULES_HPP_
#define TYR_SRC_PLANNING_PROGRAMS_RPG_RULES_HPP_

#include "../added_facts.hpp"
#include "common.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/programs/rpg.hpp"

#include <algorithm>
#include <cassert>
#include <optional>
#include <span>
#include <stdexcept>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/formalism/row_view.hpp>

/// The delete-free rules of a task's actions (the RPG program), ground and lifted alike. What only one kind has are the
/// leaves below: how a condition's facts enter a rule body, a durative action's binding literal, and how a rule is made
/// (a lifted rule binds the action's variables, then the effect's).
namespace tyr::planning::rpg_rules
{
using GroundingContext = formalism::GroundingContext<formalism::Builder, formalism::Repository>;

/**
 * Leaves
 */

/// Appends the literal of a positive fluent fact to a rule body, once.
inline void append_fact(formalism::FDRFactView<formalism::FluentTag> fact,
                        urd::builder<formalism::RuleBody<GroundTag>, formalism::Repository>& body,
                        GroundingContext& context)
{
    if (const auto literal = create_fact_literal(fact, true, context);
        literal
        && std::ranges::find(body.fluent_literals, urd::child<formalism::Literal<GroundTag, formalism::FluentTag>, formalism::Repository>(literal->index()))
               == body.fluent_literals.end())
        urd::append(body.fluent_literals, *literal);
}

inline void append_fact(formalism::LiteralView<LiftedTag, formalism::FluentTag> literal,
                        urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& body,
                        GroundingContext& /*context*/)
{
    if (std::ranges::find(body.fluent_literals, urd::child<formalism::Literal<LiftedTag, formalism::FluentTag>, formalism::Repository>(literal.index()))
        == body.fluent_literals.end())
        urd::append(body.fluent_literals, literal);
}

/// Appends to a rule body the literals of `condition` a delete-free condition keeps, each once: its static ones (a ground
/// task's hold already), and with `fluent` its positive fluent ones. The relaxation holds no values of functions: its
/// numeric constraints are taken to hold.
inline void append_delete_free(formalism::ConjunctiveConditionView<GroundTag> condition,
                               bool fluent,
                               urd::builder<formalism::RuleBody<GroundTag>, formalism::Repository>& body,
                               GroundingContext& context)
{
    if (fluent)
        for (const auto fact : positive_facts(condition))
            append_fact(fact, body, context);
}

inline void append_delete_free(formalism::ConjunctiveConditionView<LiftedTag> condition,
                               bool fluent,
                               urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& body,
                               GroundingContext& context)
{
    for (const auto literal : condition.template literals<formalism::StaticTag>())
        if (std::ranges::find(body.static_literals, urd::child<formalism::Literal<LiftedTag, formalism::StaticTag>, formalism::Repository>(literal.index()))
            == body.static_literals.end())
            urd::append(body.static_literals, literal);
    if (fluent)
        for (const auto literal : positive_facts(condition))
            append_fact(literal, body, context);
}

/// Adds the total-cost increase of `effect` to `cost`: a number or a static function term (:action-costs).
template<TaskKind Kind>
void add_effect_cost(formalism::ConditionalEffectView<Kind> effect, urd::builder<formalism::RuleCost<Kind>, formalism::Repository>& cost)
{
    const auto total_cost = effect.effect().total_cost_effect();
    if (!total_cost.has_value())
        return;
    if (total_cost->operation() != formalism::NumericEffectOperatorKind::Increase)
        throw std::invalid_argument("GENERAL action costs in the RPG heuristics: an action's cost increases total-cost.");
    std::visit(
        [&]<typename E>(const E& expression)
        {
            if constexpr (std::same_as<E, ygg::float_t>)
                cost.constant += expression;
            else if constexpr (std::same_as<E, formalism::FunctionTermView<Kind, formalism::StaticTag>>)
                urd::append(cost.terms, expression);
            else
                throw std::invalid_argument("GENERAL action costs in the RPG heuristics: an action's cost is a number or a static function term.");
        },
        total_cost->fexpr());
}

/// The rule of `action` deriving what `append_heads` appends where what `append_parts` appends holds (delete-free), at
/// `cost`. A lifted rule's variables: the action's, then `extra_variables`'. Identical rules are one rule: the second is
/// not inserted.
template<typename Variables, typename AppendParts, typename AppendHeads>
std::pair<formalism::RuleView<GroundTag>, bool> create_rule(formalism::ActionVariantView<GroundTag> /*action*/,
                                                            Variables /*extra_variables*/,
                                                            AppendParts append_parts,
                                                            AppendHeads append_heads,
                                                            formalism::RuleCostView<GroundTag> cost,
                                                            GroundingContext& context)
{
    auto body = formalism::checkout<formalism::RuleBody<GroundTag>>(context.builder());
    append_parts(*body);
    auto rule = formalism::checkout<formalism::Rule<GroundTag>>(context.builder());
    rule->body = context.destination().insert(*body, context.builder()).first;
    append_heads(rule->fluent_heads);
    rule->cost = cost;
    return context.destination().insert(*rule, context.builder());
}

inline void append_variable(formalism::VariableView variable, urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& body)
{
    if (std::ranges::find(body.variables, urd::child<formalism::Variable, formalism::Repository>(variable.index())) == body.variables.end())
        urd::append(body.variables, variable);
}

template<typename Variables, typename AppendParts, typename AppendHeads>
std::pair<formalism::RuleView<LiftedTag>, bool> create_rule(formalism::ActionVariantView<LiftedTag> action,
                                                            Variables extra_variables,
                                                            AppendParts append_parts,
                                                            AppendHeads append_heads,
                                                            formalism::RuleCostView<LiftedTag> cost,
                                                            GroundingContext& context)
{
    auto body = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(context.builder());
    for (const auto variable : formalism::variables_of(action))
        append_variable(variable, *body);
    for (const auto variable : extra_variables)
        append_variable(variable, *body);
    append_parts(*body);
    const auto inserted_body = context.destination().insert(*body, context.builder()).first;

    auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(context.builder());
    for (const auto variable : inserted_body.variables())
        urd::append(rule->variables, variable);
    rule->body = inserted_body;
    append_heads(rule->fluent_heads);
    rule->cost = cost;
    return context.destination().insert(*rule, context.builder());
}

/// The literal of `predicate` (a RunPredicates') over the binding of the durative action `action`: a ground one's objects,
/// a lifted one's parameters.
inline formalism::LiteralView<GroundTag, formalism::FluentTag>
binding_literal(formalism::ActionVariantView<GroundTag> action, formalism::PredicateView<formalism::FluentTag> predicate, GroundingContext& context)
{
    auto& repository = context.destination();
    auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::FluentTag>>(context.builder());
    atom->row = binding_row(predicate, formalism::row_of(action), context.builder(), repository);
    auto literal = formalism::checkout<formalism::Literal<GroundTag, formalism::FluentTag>>(context.builder());
    literal->polarity = true;
    literal->atom = repository.insert(*atom, context.builder()).first;
    return repository.insert(*literal, context.builder()).first;
}

inline formalism::LiteralView<LiftedTag, formalism::FluentTag>
binding_literal(formalism::ActionVariantView<LiftedTag> action, formalism::PredicateView<formalism::FluentTag> predicate, GroundingContext& context)
{
    auto& repository = context.destination();
    auto parameters = formalism::checkout<formalism::Parameters>(context.builder());
    for (const auto variable : formalism::variables_of(action))
        urd::append(parameters->variables, variable);
    auto atom = formalism::checkout<formalism::Atom<LiftedTag, formalism::FluentTag>>(context.builder());
    atom->parameters = repository.insert(*parameters, context.builder()).first;
    atom->predicate = predicate;
    for (ygg::uint_t i = 0; i < predicate.arity(); ++i)
        urd::assign(atom->terms.emplace_back(), formalism::Term(formalism::ParameterPosition(i)));
    auto literal = formalism::checkout<formalism::Literal<LiftedTag, formalism::FluentTag>>(context.builder());
    literal->polarity = true;
    literal->atom = repository.insert(*atom, context.builder()).first;
    return repository.insert(*literal, context.builder()).first;
}

/// The schema of an action: a ground action's row's relation, a lifted action itself.
inline formalism::ActionVariantView<LiftedTag> schema_of(formalism::ActionVariantView<GroundTag> action) { return formalism::row_of(action).relation(); }

inline formalism::ActionVariantView<LiftedTag> schema_of(formalism::ActionVariantView<LiftedTag> action) { return action; }

/// Lists the atoms of a ground task's fluent facts in `program` too, each once; a lifted program lists none.
inline void list_fact_atoms(formalism::TaskView<GroundTag> task, urd::builder<formalism::Program<GroundTag>, formalism::Repository>& program)
{
    auto fluent_atoms = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>> {};
    for (const auto atom : task.atoms<formalism::FluentTag>())
        fluent_atoms.insert(atom);
    for (const auto fact : task.fluent_facts())
        if (const auto atom = fact.atom(); atom && fluent_atoms.insert(*atom).second)
            urd::append(program.fluent_atoms, *atom);
}

inline void list_fact_atoms(formalism::TaskView<LiftedTag> /*task*/, urd::builder<formalism::Program<LiftedTag>, formalism::Repository>& /*program*/) {}

/**
 * The translation
 */

/// What the translation writes: the program, and the maps from its rules to the actions they come from.
template<TaskKind Kind>
struct Translation
{
    urd::builder<formalism::Program<Kind>, formalism::Repository>* program;
    GroundingContext* context;
    const typename RPGProgram<Kind>::RunPredicatesMapping* run_predicates;
    typename RPGProgram<Kind>::RuleToActionMapping* rule_to_action;
    typename RPGProgram<Kind>::RuleToActionMapping* rule_to_end;
    CostMode cost_mode;
};

/// Adds `rule` to the program (where it is new) and maps it to `action` in `mapping` (none: an unmapped rule).
template<TaskKind Kind>
void add_rule(Translation<Kind>& translation,
              formalism::ActionVariantView<Kind> action,
              const std::pair<formalism::RuleView<Kind>, bool>& rule,
              typename RPGProgram<Kind>::RuleToActionMapping* mapping)
{
    if (rule.second)
        urd::append(translation.program->rules, rule.first);
    if (mapping != nullptr)
        (*mapping)[rule.first.index()].push_back(action);
}

/// The rule of `effect` of `action`: its added atoms where the effect's condition and what `append_parts` appends hold
/// (delete-free), at `cost`; none for an effect that adds none.
template<TaskKind Kind, typename AppendParts>
std::optional<std::pair<formalism::RuleView<Kind>, bool>> create_effect_rule(Translation<Kind>& translation,
                                                                             formalism::ActionVariantView<Kind> action,
                                                                             formalism::ConditionalEffectView<Kind> effect,
                                                                             AppendParts append_parts,
                                                                             formalism::RuleCostView<Kind> cost)
{
    if (std::ranges::empty(effect.effect().atoms(true)))
        return std::nullopt;
    return create_rule(
        action,
        effect.variables(),
        [&](auto& body)
        {
            append_parts(body);
            append_delete_free(effect.condition(), true, body, *translation.context);
        },
        [&](auto& heads)
        {
            for (const auto atom : effect.effect().atoms(true))
                urd::append(heads, atom);
        },
        cost,
        *translation.context);
}

/// Adds the rules of the effects of `root` (each once: outcomes may share an effect), where what `append_parts` appends
/// holds, each at `cost_of(effect)`, mapped to `action` in `mapping`.
template<TaskKind Kind, typename Root, typename AppendParts, typename CostOf>
void add_effect_rules(Translation<Kind>& translation,
                      formalism::ActionVariantView<Kind> action,
                      Root root,
                      AppendParts append_parts,
                      CostOf cost_of,
                      typename RPGProgram<Kind>::RuleToActionMapping* mapping)
{
    auto seen = urd::Store<urd::set<formalism::ConditionalEffectView<Kind>>> {};
    formalism::for_each_effect(root,
                               [&](formalism::ConditionalEffectView<Kind> effect, formalism::OutcomePath /*path*/)
                               {
                                   if (!seen.insert(effect).second)
                                       return;
                                   if (const auto rule = create_effect_rule(translation, action, effect, append_parts, cost_of(effect)))
                                       add_rule(translation, action, *rule, mapping);
                               });
}

/// Adds the rule deriving `literal`'s atom where what `append_parts` appends holds, at cost 1, mapped to `action` in
/// `mapping`.
template<TaskKind Kind, typename AppendParts>
void add_fact_rule(Translation<Kind>& translation,
                   formalism::ActionVariantView<Kind> action,
                   formalism::LiteralView<Kind, formalism::FluentTag> literal,
                   AppendParts append_parts,
                   typename RPGProgram<Kind>::RuleToActionMapping& mapping)
{
    add_rule(translation,
             action,
             create_rule(
                 action,
                 std::span<const formalism::VariableView> {},
                 append_parts,
                 [&](auto& heads) { urd::append(heads, literal.atom()); },
                 constant_cost<Kind>(1, *translation.context),
                 *translation.context),
             &mapping);
}

/// The rules of the instantaneous action `action` (`instantaneous`): one per conditional effect that adds, where its
/// condition holds, mapped to it (`rule_to_action`). Each costs 1, or with GENERAL costs what applying the action does
/// where its effect fires: the costs of the action's unconditional effects, and that of its effect if conditional.
template<TaskKind Kind, formalism::InstantaneousActionRecordView V>
void translate_snap_actions(Translation<Kind>& translation, formalism::ActionVariantView<Kind> action, V instantaneous)
{
    auto& context = *translation.context;
    add_effect_rules(
        translation,
        action,
        instantaneous,
        [&](auto& body) { append_delete_free(formalism::condition_of(action), true, body, context); },
        [&](formalism::ConditionalEffectView<Kind> effect)
        {
            if (translation.cost_mode == CostMode::UNIT)
                return constant_cost<Kind>(1, context);
            auto cost = formalism::checkout<formalism::RuleCost<Kind>>(context.builder());
            for (const auto unconditional : instantaneous.effects())
                if (unconditional.is_unconditional())
                    add_effect_cost(unconditional, *cost);
            if (!effect.is_unconditional())
                add_effect_cost(effect, *cost);
            return context.destination().insert(*cost, context.builder()).first;
        },
        translation.rule_to_action);
}

/// The rules of the durative action `action` (`durative`). Its start derives its running fact (`run_predicates`') and
/// its start effects from its start's condition, bound as strongly as its later conditions allow: also the static
/// literals of its over-all and end conditions (no effect changes them: a start they rule out never ends) and the
/// positive over-all facts no start effect may add (right after the start they hold only where they held before);
/// mapped to it (`rule_to_action`). Its end derives its ended fact and its end effects from its running fact and its
/// over-all and end conditions (its start's condition held at the start, not necessarily now); mapped to it
/// (`rule_to_end`). Its timed effects fire where it runs, at no cost (no snap-action), also on the static literals of
/// their start part and on their over-all part.
template<TaskKind Kind, formalism::DurativeActionRecordView V>
void translate_snap_actions(Translation<Kind>& translation, formalism::ActionVariantView<Kind> action, V durative)
{
    if (translation.cost_mode == CostMode::GENERAL)
        throw std::invalid_argument("GENERAL action costs are unsupported for durative actions in the RPG heuristics; use CostMode::UNIT.");
    auto& context = *translation.context;
    const auto unit = [&](formalism::ConditionalEffectView<Kind> /*effect*/) { return constant_cost<Kind>(1, context); };
    const auto& run = translation.run_predicates->at(schema_of(action).index());
    auto start_added = AddedFacts<Kind> {};
    const auto at_start = [&](auto& body)
    {
        append_delete_free(formalism::condition_of(action), true, body, context);
        append_delete_free(durative.over_all(), false, body, context);
        append_delete_free(durative.end().condition(), false, body, context);
        for_each_over_all_fact_held_before<Kind>(durative, start_added, [&](const auto fact) { append_fact(fact, body, context); });
    };
    const auto running = binding_literal(action, run.running, context);
    const auto while_running = [&](auto& body)
    {
        urd::append(body.fluent_literals, running);
        append_delete_free(durative.over_all(), true, body, context);
        append_delete_free(durative.end().condition(), true, body, context);
    };

    add_fact_rule(translation, action, running, at_start, *translation.rule_to_action);
    add_effect_rules(translation, action, durative.start(), at_start, unit, translation.rule_to_action);
    add_fact_rule(translation, action, binding_literal(action, run.ended, context), while_running, *translation.rule_to_end);
    add_effect_rules(translation, action, durative.end(), while_running, unit, translation.rule_to_end);
    for (const auto timed : durative.timed_effects())
        if (const auto rule = create_effect_rule(
                translation,
                action,
                timed.effect(),
                [&](auto& body)
                {
                    while_running(body);
                    append_delete_free(timed.start_condition(), false, body, context);
                    append_delete_free(timed.over_all_condition(), true, body, context);
                },
                constant_cost<Kind>(0, context)))
            add_rule(translation, action, *rule, nullptr);
}

/// The delete-free program of `task`: its symbols, its goal's positive facts, the run predicates of its durative actions
/// (`run_predicates`), and the rules of each action's snap-actions, at their cost in `cost_mode` (RunPredicates): one
/// per conditional effect, those of every outcome of its choices too (all outcomes relaxed), each once, mapped to the
/// action (`rule_to_action`; a durative action's start) or to a durative action's end (`rule_to_end`).
template<TaskKind Kind>
formalism::ProgramView<Kind> create_rpg_program(formalism::TaskView<Kind> task,
                                                typename RPGProgram<Kind>::RuleToActionMapping& rule_to_action,
                                                typename RPGProgram<Kind>::RuleToActionMapping& rule_to_end,
                                                typename RPGProgram<Kind>::RunPredicatesMapping& run_predicates,
                                                CostMode cost_mode,
                                                formalism::Repository& destination)
{
    auto builder = formalism::Builder();
    auto context = GroundingContext(builder, destination);
    auto program = formalism::checkout<formalism::Program<Kind>>(builder);

    translate_task_symbols(task, *program);
    list_fact_atoms(task, *program);

    auto goal = formalism::checkout<formalism::RuleBody<GroundTag>>(builder);
    for (const auto fact : positive_facts(task.goal()))
        append_fact(fact, *goal, context);
    urd::assign(program->goal, destination.insert(*goal, builder).first);

    for (const auto action : task.domain().actions())
        if (formalism::is_durative(action))
        {
            const auto run = create_run_predicates(action, context);
            for (const auto predicate : { run.running, run.ended })
            {
                assert(predicate.index().value == program->fluent_predicates.size());
                urd::append(program->fluent_predicates, predicate);
            }
            run_predicates[action.index()] = run;
        }

    auto translation = Translation<Kind> { &*program, &context, &run_predicates, &rule_to_action, &rule_to_end, cost_mode };
    for (const auto action : actions_of(task))
        std::visit([&](auto concrete) { translate_snap_actions(translation, action, concrete); }, action.variant());

    return destination.insert(*program, builder).first;
}

}  // namespace tyr::planning::rpg_rules

#endif
