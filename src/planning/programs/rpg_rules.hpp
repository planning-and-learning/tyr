// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_PROGRAMS_RPG_RULES_HPP_
#define TYR_SRC_PLANNING_PROGRAMS_RPG_RULES_HPP_

#include "../added_facts.hpp"
#include "common.hpp"
#include "tyr/datalog/translator/positive_normal_form.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/insert_row.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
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

/// Appends the literal of a positive fluent fact to a rule body (its insert drops a repeated one: its literals are
/// sorted and unique).
inline void append_fact(formalism::FDRFactView<formalism::FluentTag> fact,
                        urd::builder<formalism::RuleBody<GroundTag>, formalism::Repository>& body,
                        GroundingContext& context)
{
    if (const auto literal = create_fact_literal(fact, true, context))
        urd::append(body.fluent_literals, urd::record(*literal));
}

inline void append_fact(formalism::LiteralView<LiftedTag, formalism::FluentTag> literal,
                        urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& body,
                        GroundingContext& context)
{ urd::append(urd::builder_of(body.fluent_literals, context.builder()).elements, urd::record(literal)); }

/// The rules of the actions, and the actions they come from: those of a durative action's start and of its end.
template<TaskKind Kind>
struct ActionRules
{
    urd::Sequence<formalism::RuleView<Kind>> rules;
    RuleToActionMapping<Kind> start;
    RuleToActionMapping<Kind> end;
};

/// What the translation of the actions reads and writes: the rules for the atoms they add or, given the `complements` of a
/// positive normal form (ground tasks only), the delete rules: their heads are the atoms with a complement they make false.
template<TaskKind Kind>
struct Translation
{
    GroundingContext* context;
    const RunPredicatesMapping* run_predicates;
    ActionRules<Kind>* actions;
    CostMode cost_mode;
    bool positive_normal_form;
    const datalog::Complements<formalism::FluentTag>* complements = nullptr;
};

/// Appends to a rule body the literals of `condition` a delete-free condition keeps: its static ones (a ground
/// task's hold already), and with `fluent` its positive fluent ones; in positive normal form its negated
/// fluent ones and its derived ones too. The relaxation holds no values of functions: its numeric constraints are taken to
/// hold.
template<TaskKind Kind>
void append_delete_free(formalism::ConjunctiveConditionView<GroundTag> condition,
                        bool fluent,
                        urd::builder<formalism::RuleBody<GroundTag>, formalism::Repository>& body,
                        Translation<Kind>& translation)
{
    if (!fluent)
        return;
    for (const auto fact : positive_facts(condition))
        append_fact(fact, body, *translation.context);
    if (!translation.positive_normal_form)
        return;
    for (const auto literal : condition.literals(formalism::DerivedTag {}))
        urd::append(body.derived_literals, urd::record(literal));
    // A variable without a value holds none of its atoms.
    for (const auto fact : positive_facts(condition))
        if (!fact.has_value())
            for (const auto atom : fact.variable().atoms())
                urd::append(body.fluent_literals, urd::data<formalism::Literal<GroundTag, formalism::FluentTag>>(atom.index(), false));
    for (const auto fact : condition.facts(formalism::NegativeTag {}))
        if (const auto literal = create_fact_literal(fact, false, *translation.context))
            urd::append(body.fluent_literals, urd::record(*literal));
}

inline void append_delete_free(formalism::ConjunctiveConditionView<LiftedTag> condition,
                               bool fluent,
                               urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& body,
                               Translation<LiftedTag>& translation)
{
    auto& context = *translation.context;
    for (const auto literal : condition.literals(formalism::StaticTag {}))
        urd::append(urd::builder_of(body.static_literals, context.builder()).elements, urd::record(literal));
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
/// `cost`. A lifted rule's variables: the action's, then `extra_variables`'. Identical rules are one rule.
template<typename Variables, typename AppendParts, typename AppendHeads>
formalism::RuleView<GroundTag> create_rule(formalism::ActionVariantView<GroundTag> /*action*/,
                                           Variables /*extra_variables*/,
                                           AppendParts append_parts,
                                           AppendHeads append_heads,
                                           formalism::RuleCostView<GroundTag> cost,
                                           GroundingContext& context)
{
    auto rule = formalism::checkout<formalism::Rule<GroundTag>>(context.builder());
    append_parts(urd::builder_of(rule->body, context.builder()));
    append_heads(rule->fluent_heads);
    rule->cost = cost;
    return context.destination().insert(*rule, context.builder()).first;
}

inline void append_variable(formalism::VariableView variable, urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& body)
{
    if (std::ranges::find(body.variables, urd::child<formalism::Variable, formalism::Repository>(variable.index())) == body.variables.end())
        urd::append(body.variables, variable);
}

template<typename Variables, typename AppendParts, typename AppendHeads>
formalism::RuleView<LiftedTag> create_rule(formalism::ActionVariantView<LiftedTag> action,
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
    urd::extend(rule->variables, inserted_body.variables());
    rule->body = inserted_body;
    append_heads(rule->fluent_heads);
    rule->cost = cost;
    return context.destination().insert(*rule, context.builder()).first;
}

/// The literal of `predicate` (a RunPredicates') over the binding of the durative action `action`: a ground one's objects,
/// a lifted one's parameters.
inline formalism::LiteralView<GroundTag, formalism::FluentTag>
binding_literal(formalism::ActionVariantView<GroundTag> action, formalism::PredicateView<formalism::FluentTag> predicate, GroundingContext& context)
{
    auto& repository = context.destination();
    const auto row = formalism::insert_row(predicate, formalism::row_of(action).values(), repository, context.builder());
    const auto atom = formalism::insert_ground(row, repository, context.builder());
    return { urd::data<formalism::Literal<GroundTag, formalism::FluentTag>>(atom.index(), true), &repository };
}

inline formalism::LiteralView<LiftedTag, formalism::FluentTag>
binding_literal(formalism::ActionVariantView<LiftedTag> action, formalism::PredicateView<formalism::FluentTag> predicate, GroundingContext& context)
{
    auto& repository = context.destination();
    auto atom = formalism::checkout<formalism::Atom<LiftedTag, formalism::FluentTag>>(context.builder());
    urd::extend(urd::builder_of(atom->parameters, context.builder()).variables, formalism::variables_of(action));
    atom->predicate = predicate;
    for (ygg::uint_t i = 0; i < predicate.arity(); ++i)
        urd::assign(atom->terms.emplace_back(), formalism::Term(formalism::ParameterPosition(i)));
    return { urd::data<formalism::Literal<LiftedTag, formalism::FluentTag>>(repository.insert(*atom, context.builder()).first.index(), true), &repository };
}

/// The schema of an action: a ground action's row's relation, a lifted action itself.
inline formalism::ActionVariantView<LiftedTag> schema_of(formalism::ActionVariantView<GroundTag> action) { return formalism::row_of(action).relation(); }

inline formalism::ActionVariantView<LiftedTag> schema_of(formalism::ActionVariantView<LiftedTag> action) { return action; }

/// Lists the atoms of a ground task's fluent facts in `program` too, each once; a lifted program lists none.
inline void list_fact_atoms(formalism::TaskView<GroundTag> task, urd::builder<formalism::Program<GroundTag>, formalism::Repository>& program)
{
    auto fluent_atoms = urd::Set<formalism::AtomView<GroundTag, formalism::FluentTag>> {};
    for (const auto atom : task.atoms(formalism::FluentTag {}))
        fluent_atoms.insert(atom);
    for (const auto fact : task.fluent_facts())
        if (const auto atom = fact.atom(); atom && fluent_atoms.insert(*atom).second)
            urd::append(program.fluent_atoms, *atom);
}

inline void list_fact_atoms(formalism::TaskView<LiftedTag> /*task*/, urd::builder<formalism::Program<LiftedTag>, formalism::Repository>& /*program*/) {}

/**
 * The translation
 */

/// Adds `rule` (the program's insert drops a repeated one: its rules are sorted and unique) and maps it to `action` in
/// `mapping` (none: an unmapped rule).
template<TaskKind Kind>
void add_rule(Translation<Kind>& translation, formalism::ActionVariantView<Kind> action, formalism::RuleView<Kind> rule, RuleToActionMapping<Kind>* mapping)
{
    translation.actions->rules.push_back(rule);
    if (mapping != nullptr)
        (*mapping)[rule.index()].push_back(action);
}

/// The atoms with a complement that a ground effect makes false: those it deletes, and the others of each variable it gives a
/// value.
inline urd::Sequence<formalism::AtomView<GroundTag, formalism::FluentTag>>
falsified_atoms(const auto& add_facts, const auto& del_facts, const datalog::Complements<formalism::FluentTag>& complements)
{
    auto result = urd::Sequence<formalism::AtomView<GroundTag, formalism::FluentTag>> {};
    for (const auto fact : del_facts)
        if (const auto atom = fact.atom(); atom && complements.contains(atom->index()))
            result.push_back(*atom);
    for (const auto fact : add_facts)
        for (const auto atom : fact.variable().atoms())
            if (atom.index() != fact.atom_index() && complements.contains(atom.index()))
                result.push_back(atom);
    return result;
}

/// Adds the rule of `effect` of `action`: its atoms where the effect's condition and what `append_parts` appends hold
/// (delete-free), at `cost`, mapped to `action` in `mapping` (none: unmapped); none for an effect without such atoms.
template<TaskKind Kind, typename AppendParts>
void add_effect_rule(Translation<Kind>& translation,
                     formalism::ActionVariantView<Kind> action,
                     formalism::ConditionalEffectView<Kind> effect,
                     AppendParts append_parts,
                     formalism::RuleCostView<Kind> cost,
                     RuleToActionMapping<Kind>* mapping)
{
    const auto add = [&](auto atoms)
    {
        if (std::ranges::empty(atoms))
            return;
        const auto rule = create_rule(
            action,
            effect.variables(),
            [&](auto& body)
            {
                append_parts(body);
                append_delete_free(effect.condition(), true, body, translation);
            },
            [&](auto& heads) { urd::extend(heads, atoms); },
            cost,
            *translation.context);
        add_rule(translation, action, rule, mapping);
    };
    if constexpr (std::same_as<Kind, GroundTag>)
        if (translation.complements != nullptr)
        {
            add(falsified_atoms(effect.effect().add_facts(), effect.effect().del_facts(), *translation.complements));
            return;
        }
    add(effect.effect().atoms(true));
}

/// Adds the rules of the effects of `root` (each once: outcomes may share an effect), where what `append_parts` appends
/// holds, each at `cost_of(effect)`, mapped to `action` in `mapping`.
template<TaskKind Kind, typename Root, typename AppendParts, typename CostOf>
void add_effect_rules(Translation<Kind>& translation,
                      formalism::ActionVariantView<Kind> action,
                      Root root,
                      AppendParts append_parts,
                      CostOf cost_of,
                      RuleToActionMapping<Kind>& mapping)
{
    auto seen = urd::Set<formalism::ConditionalEffectView<Kind>> {};
    formalism::for_each_effect(root,
                               [&](formalism::ConditionalEffectView<Kind> effect, formalism::OutcomePath /*path*/)
                               {
                                   if (seen.insert(effect).second)
                                       add_effect_rule(translation, action, effect, append_parts, cost_of(effect), &mapping);
                               });
}

/// Adds the rule deriving `literal`'s atom where what `append_parts` appends holds, at cost 1, mapped to `action` in
/// `mapping`; no delete rule: the literal's predicate is the program's own.
template<TaskKind Kind, typename AppendParts>
void add_fact_rule(Translation<Kind>& translation,
                   formalism::ActionVariantView<Kind> action,
                   formalism::LiteralView<Kind, formalism::FluentTag> literal,
                   AppendParts append_parts,
                   RuleToActionMapping<Kind>& mapping)
{
    if (translation.complements != nullptr)
        return;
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
/// condition holds, mapped to it (`start`). Each costs 1, or with GENERAL costs what applying the action does
/// where its effect fires: the costs of the action's unconditional effects, and that of its effect if conditional
/// (GENERAL_PLUS_ONE: + 1).
template<TaskKind Kind, formalism::InstantaneousActionRecordView V>
void translate_snap_actions(Translation<Kind>& translation, formalism::ActionVariantView<Kind> action, V instantaneous)
{
    auto& context = *translation.context;
    add_effect_rules(
        translation,
        action,
        instantaneous,
        [&](auto& body) { append_delete_free(formalism::condition_of(action), true, body, translation); },
        [&](formalism::ConditionalEffectView<Kind> effect)
        {
            if (translation.cost_mode == CostMode::UNIT)
                return constant_cost<Kind>(1, context);
            auto cost = formalism::checkout<formalism::RuleCost<Kind>>(context.builder());
            if (translation.cost_mode == CostMode::GENERAL_PLUS_ONE)
                cost->constant += 1;
            for (const auto unconditional : instantaneous.effects())
                if (unconditional.is_unconditional())
                    add_effect_cost(unconditional, *cost);
            if (!effect.is_unconditional())
                add_effect_cost(effect, *cost);
            return context.destination().insert(*cost, context.builder()).first;
        },
        translation.actions->start);
}

/// The rules of the durative action `action` (`durative`). Its start derives its running fact (`run_predicates`') and
/// its start effects from its start's condition, bound as strongly as its later conditions allow: also the static
/// literals of its over-all and end conditions (no effect changes them: a start they rule out never ends) and the
/// positive over-all facts no start effect may add (right after the start they hold only where they held before);
/// mapped to it (`start`). Its end derives its ended fact and its end effects from its running fact and its
/// over-all and end conditions (its start's condition held at the start, not necessarily now); mapped to it
/// (`end`). Its timed effects fire where it runs, at no cost (no snap-action), also on the static literals of
/// their start part and on their over-all part.
template<TaskKind Kind, formalism::DurativeActionRecordView V>
void translate_snap_actions(Translation<Kind>& translation, formalism::ActionVariantView<Kind> action, V durative)
{
    if (translation.cost_mode != CostMode::UNIT)
        throw std::invalid_argument("GENERAL action costs are unsupported for durative actions in the RPG heuristics; use CostMode::UNIT.");
    auto& context = *translation.context;
    const auto unit = [&](formalism::ConditionalEffectView<Kind> /*effect*/) { return constant_cost<Kind>(1, context); };
    const auto& run = translation.run_predicates->at(schema_of(action).index());
    auto start_added = AddedFacts<Kind> {};
    const auto at_start = [&](auto& body)
    {
        append_delete_free(formalism::condition_of(action), true, body, translation);
        append_delete_free(durative.over_all(), false, body, translation);
        append_delete_free(durative.end().condition(), false, body, translation);
        for_each_over_all_fact_held_before<Kind>(durative, start_added, [&](const auto fact) { append_fact(fact, body, context); });
    };
    const auto running = binding_literal(action, run.running, context);
    const auto while_running = [&](auto& body)
    {
        // A lifted body holds its fluent literals as a list record, a ground rule body in place.
        if constexpr (urd::Child<std::remove_cvref_t<decltype(body.fluent_literals)>>)
            urd::append(urd::builder_of(body.fluent_literals, context.builder()).elements, urd::record(running));
        else
            urd::append(body.fluent_literals, urd::record(running));
        append_delete_free(durative.over_all(), true, body, translation);
        append_delete_free(durative.end().condition(), true, body, translation);
    };

    add_fact_rule(translation, action, running, at_start, translation.actions->start);
    add_effect_rules(translation, action, durative.start(), at_start, unit, translation.actions->start);
    add_fact_rule(translation, action, binding_literal(action, run.ended, context), while_running, translation.actions->end);
    add_effect_rules(translation, action, durative.end(), while_running, unit, translation.actions->end);
    for (const auto timed : durative.timed_effects())
        add_effect_rule(
            translation,
            action,
            timed.effect(),
            [&](auto& body)
            {
                while_running(body);
                append_delete_free(timed.start_condition(), false, body, translation);
                append_delete_free(timed.over_all_condition(), true, body, translation);
            },
            constant_cost<Kind>(0, context),
            static_cast<RuleToActionMapping<Kind>*>(nullptr));
}

/// A task's delete-free program, and what its rules and run predicates stand for.
template<TaskKind Kind>
struct DeleteFreeProgram
{
    formalism::ProgramView<Kind> program;
    ActionRules<Kind> actions;
    RunPredicatesMapping run_predicates;
};

template<TaskKind Kind>
void translate_actions(Translation<Kind>& translation, formalism::TaskView<Kind> task)
{
    for (const auto action : actions_of(task))
        std::visit([&](auto concrete) { translate_snap_actions(translation, action, concrete); }, action.variant());
}

/// The delete-free program of `task`: its symbols, its goal's positive facts, the run predicates of its durative actions
/// (`run_predicates`), and the rules of each action's snap-actions, at their cost in `cost_mode` (RunPredicates): one
/// per conditional effect, those of every outcome of its choices too (all outcomes relaxed), each once, mapped to the
/// action (`start`: a durative action's start) or to a durative action's end (`end`). For `positive_normal_form`
/// (ground tasks only) the conditions keep their negated and derived literals, and the axioms are rules too.
template<TaskKind Kind>
DeleteFreeProgram<Kind>
create_rpg_program(formalism::TaskView<Kind> task, CostMode cost_mode, formalism::Repository& destination, bool positive_normal_form = false)
{
    auto actions = ActionRules<Kind> {};
    auto run_predicates = RunPredicatesMapping {};
    auto builder = formalism::Builder();
    auto context = GroundingContext(builder, destination);
    auto program = formalism::checkout<formalism::Program<Kind>>(builder);

    translate_task_symbols(task, *program);
    list_fact_atoms(task, *program);

    auto translation = Translation<Kind> { &context, &run_predicates, &actions, cost_mode, positive_normal_form };

    auto goal = formalism::checkout<formalism::RuleBody<GroundTag>>(builder);
    append_delete_free(task.goal(), true, *goal, translation);  // ground for a lifted task too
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

    translate_actions(translation, task);
    urd::extend(program->rules, actions.rules);

    // The axioms keep their static literals and numeric constraints: where these may fail, so may the axiom.
    if constexpr (std::same_as<Kind, GroundTag>)
        if (positive_normal_form)
            for (const auto axiom : task.ground_axioms())
                urd::append(program->rules, create_axiom_rule(axiom, context));

    return { destination.insert(*program, builder).first, std::move(actions), std::move(run_predicates) };
}

/// The delete rules of `task`, whose program in positive normal form has the run predicates and these complements: those of its
/// actions, and of its timed initial literals, which come true whatever the plan does.
inline ActionRules<GroundTag> create_delete_rules(formalism::TaskView<GroundTag> task,
                                                  CostMode cost_mode,
                                                  const RunPredicatesMapping& run_predicates,
                                                  const datalog::Complements<formalism::FluentTag>& complements,
                                                  formalism::Repository& destination)
{
    auto result = ActionRules<GroundTag> {};
    auto builder = formalism::Builder();
    auto context = GroundingContext(builder, destination);
    auto translation = Translation<GroundTag> { &context, &run_predicates, &result, cost_mode, true, &complements };
    translate_actions(translation, task);
    for (const auto timed_literal : task.timed_literals())
    {
        const auto atoms = falsified_atoms(timed_literal.add_facts(), timed_literal.del_facts(), complements);
        if (atoms.empty())
            continue;
        auto rule = formalism::checkout<formalism::Rule<GroundTag>>(builder);
        urd::extend(rule->fluent_heads, atoms);
        rule->cost = constant_cost<GroundTag>(0, context);
        result.rules.push_back(destination.insert(*rule, builder).first);
    }
    return result;
}

}  // namespace tyr::planning::rpg_rules

#endif
