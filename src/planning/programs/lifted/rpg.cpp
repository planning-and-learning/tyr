// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/rpg.hpp"

#include "../common.hpp"
#include "../layered_program.hpp"
#include "tyr/datalog/rule_splitting.hpp"
#include "tyr/datalog/static_literal_decomposition.hpp"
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
#include <span>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{
void append_variable(formalism::VariableView variable, urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& conj_cond)
{
    const auto child = urd::child<formalism::Variable, formalism::Repository>(variable.index());
    if (std::ranges::find(conj_cond.variables, child) == conj_cond.variables.end())
        urd::append(conj_cond.variables, variable);
}

auto create_delete_free_goal(formalism::ConjunctiveConditionView<GroundTag> goal,
                             formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto conj_cond = formalism::checkout<formalism::RuleBody<GroundTag>>(context.builder());

    for (const auto fact : goal.facts<formalism::PositiveTag>())
        if (const auto literal = create_fact_literal(fact, true, context))
            urd::append(conj_cond->fluent_literals, *literal);

    return context.destination().insert(*conj_cond, context.builder());
}

/// Appends to `conj_cond` the literals of `condition` a delete-free condition keeps, each once: its static ones, and with
/// `fluent` its positive fluent ones. The relaxation holds no values of functions: its numeric constraints are taken to
/// hold.
void append_delete_free_literals(formalism::ConjunctiveConditionView<LiftedTag> condition,
                                 bool fluent,
                                 urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& conj_cond)
{
    for (const auto literal : condition.template literals<formalism::StaticTag>())
        if (std::ranges::find(conj_cond.static_literals, urd::child<formalism::Literal<LiftedTag, formalism::StaticTag>, formalism::Repository>(literal.index()))
            == conj_cond.static_literals.end())
            urd::append(conj_cond.static_literals, literal);
    if (fluent)
        for (const auto literal : condition.template literals<formalism::FluentTag>())
            if (literal.polarity()
                && std::ranges::find(conj_cond.fluent_literals, urd::child<formalism::Literal<LiftedTag, formalism::FluentTag>, formalism::Repository>(literal.index()))
                       == conj_cond.fluent_literals.end())
                urd::append(conj_cond.fluent_literals, literal);
}

/// The rule of `action` deriving `heads` (an atom list's appender) where what `append_parts` appends holds (delete-free),
/// at `cost`. Its variables: the action's, then `extra_variables`'.
template<typename Variables, typename AppendParts, typename AppendHeads>
auto create_rpg_rule(formalism::ActionVariantView<LiftedTag> action,
                     Variables extra_variables,
                     AppendParts append_parts,
                     AppendHeads append_heads,
                     ygg::float_t cost,
                     formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto conj_cond = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(context.builder());
    for (const auto variable : formalism::variables_of(action))
        append_variable(variable, *conj_cond);
    for (const auto variable : extra_variables)
        append_variable(variable, *conj_cond);
    append_parts(*conj_cond);
    const auto body = context.destination().insert(*conj_cond, context.builder()).first;

    auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(context.builder());
    for (const auto variable : body.variables())
        urd::append(rule->variables, variable);
    rule->body = body;
    append_heads(rule->fluent_heads);
    rule->cost = cost;
    return context.destination().insert(*rule, context.builder());
}

/// The rule of `cond_eff` of `action`: its positive literals where the effect's condition and what `append_parts`
/// appends hold (delete-free), at `cost`. Its variables: the action's, then the effect's.
template<typename AppendParts>
auto create_effect_rule(formalism::ActionVariantView<LiftedTag> action,
                        formalism::ConditionalEffectView<LiftedTag> cond_eff,
                        AppendParts append_parts,
                        ygg::float_t cost,
                        formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    return create_rpg_rule(
        action,
        cond_eff.variables(),
        [&](auto& conj_cond)
        {
            append_parts(conj_cond);
            append_delete_free_literals(cond_eff.condition(), true, conj_cond);
        },
        [&](auto& heads)
        {
            for (const auto literal : cond_eff.effect().literals())
                if (literal.polarity())  /// ignore delete effects
                    urd::append(heads, literal.atom());
        },
        cost,
        context);
}

bool has_add(formalism::ConditionalEffectView<LiftedTag> cond_eff)
{ return std::ranges::any_of(cond_eff.effect().literals(), [](const auto literal) { return literal.polarity(); }); }

/// The atom of `predicate` (a RunPredicates') over `action`'s parameters.
formalism::AtomView<LiftedTag, formalism::FluentTag> create_binding_atom(formalism::ActionVariantView<LiftedTag> action,
                                                                         formalism::PredicateView<formalism::FluentTag> predicate,
                                                                         formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto parameters = formalism::checkout<formalism::Parameters>(context.builder());
    for (const auto variable : formalism::variables_of(action))
        urd::append(parameters->variables, variable);
    auto atom = formalism::checkout<formalism::Atom<LiftedTag, formalism::FluentTag>>(context.builder());
    atom->parameters = context.destination().insert(*parameters, context.builder()).first;
    atom->predicate = predicate;
    for (ygg::uint_t i = 0; i < predicate.arity(); ++i)
        urd::assign(atom->terms.emplace_back(), formalism::Term(formalism::ParameterPosition(i)));
    return context.destination().insert(*atom, context.builder()).first;
}

/// Appends what a durative action needs after its start (for its end and timed effects, beside its running fact): the
/// static and positive fluent literals of its over-all condition and of its end condition.
template<typename DurativeAction>
void append_after_start(DurativeAction durative_action, urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& conj_cond)
{
    append_delete_free_literals(durative_action.over_all(), true, conj_cond);
    append_delete_free_literals(durative_action.end().condition(), true, conj_cond);
}

using RuleToActionMapping = RPGProgram<LiftedTag>::RuleToActionMapping;
using Program = urd::builder<formalism::Program<LiftedTag>, formalism::Repository>;
using GroundingContext = formalism::GroundingContext<formalism::Builder, formalism::Repository>;

/// Adds `rule` to `program` and maps it to `action` in `mapping` (none: an unmapped rule).
void add_rule(formalism::ActionVariantView<LiftedTag> action, formalism::RuleView<LiftedTag> rule, RuleToActionMapping* mapping, Program& program)
{
    urd::append(program.rules, rule);
    if (mapping != nullptr)
        (*mapping)[rule.index()].push_back(action);
}

/// Adds the rules of the effects of `root` that add (each once: outcomes may share an effect), where what
/// `append_parts` appends holds, at `cost`, mapped to `action` in `mapping`.
template<typename Root, typename AppendParts>
void add_effect_rules(formalism::ActionVariantView<LiftedTag> action,
                      Root root,
                      AppendParts append_parts,
                      ygg::float_t cost,
                      RuleToActionMapping* mapping,
                      Program& program,
                      GroundingContext& context)
{
    auto seen = urd::Store<urd::set<formalism::ConditionalEffectView<LiftedTag>>> {};
    formalism::for_each_effect(root,
                               [&](formalism::ConditionalEffectView<LiftedTag> effect, formalism::OutcomePath /*path*/)
                               {
                                   if (seen.insert(effect).second && has_add(effect))
                                       add_rule(action, create_effect_rule(action, effect, append_parts, cost, context).first, mapping, program);
                               });
}

/// The rules of the instantaneous action `action` (`instantaneous`): one per conditional effect that adds, where its
/// condition holds, mapped to it (`rule_to_action`).
template<formalism::InstantaneousActionRecordView V>
void translate_snap_actions(formalism::ActionVariantView<LiftedTag> action,
                            V instantaneous,
                            const RPGProgram<LiftedTag>::RunPredicatesMapping& /*run_predicates*/,
                            Program& program,
                            GroundingContext& context,
                            RuleToActionMapping& rule_to_action,
                            RuleToActionMapping& /*rule_to_end*/)
{
    add_effect_rules(
        action,
        instantaneous,
        [&](auto& conj_cond) { append_delete_free_literals(formalism::condition_of(action), true, conj_cond); },
        1,
        &rule_to_action,
        program,
        context);
}

/// The rules of the durative action `action` (`durative`). Its start derives its running fact (`run_predicates`') and
/// its start effects from its start's condition, bound as the applicable action program binds its start: also the
/// static literals of its over-all and end conditions (no effect changes them: a start they rule out never ends) and the
/// positive over-all literals of predicates no start effect adds (right after the start they hold only where they held
/// before); mapped to it (`rule_to_action`). Its end derives its ended fact and its end effects from its running fact and
/// its over-all and end conditions (append_after_start; its start's condition held at the start, not necessarily now);
/// mapped to it (`rule_to_end`). Its timed effects fire where it runs, at no cost (no snap-action), also on the static
/// literals of their start part and their over-all part.
template<formalism::DurativeActionRecordView V>
void translate_snap_actions(formalism::ActionVariantView<LiftedTag> action,
                            V durative,
                            const RPGProgram<LiftedTag>::RunPredicatesMapping& run_predicates,
                            Program& program,
                            GroundingContext& context,
                            RuleToActionMapping& rule_to_action,
                            RuleToActionMapping& rule_to_end)
{
    const auto no_variables = std::span<const formalism::VariableView> {};
    const auto& run = run_predicates.at(action.index());
    auto added = urd::Store<urd::set<urd::index<formalism::Predicate<formalism::FluentTag>>>> {};
    formalism::for_each_effect(durative.start(),
                               [&](formalism::ConditionalEffectView<LiftedTag> effect, formalism::OutcomePath /*path*/)
                               {
                                   for (const auto literal : effect.effect().literals())
                                       if (literal.polarity())
                                           added.insert(literal.atom().predicate().index());
                               });
    const auto at_start = [&](auto& conj_cond)
    {
        append_delete_free_literals(formalism::condition_of(action), true, conj_cond);
        append_delete_free_literals(durative.over_all(), false, conj_cond);
        append_delete_free_literals(durative.end().condition(), false, conj_cond);
        for (const auto literal : durative.over_all().template literals<formalism::FluentTag>())
            if (literal.polarity() && !added.contains(literal.atom().predicate().index()))
                urd::append(conj_cond.fluent_literals, literal);
    };
    auto running = formalism::checkout<formalism::Literal<LiftedTag, formalism::FluentTag>>(context.builder());
    running->polarity = true;
    running->atom = create_binding_atom(action, run.running, context);
    const auto running_literal = context.destination().insert(*running, context.builder()).first;
    const auto while_running = [&](auto& conj_cond)
    {
        urd::append(conj_cond.fluent_literals, running_literal);
        append_after_start(durative, conj_cond);
    };

    add_rule(action,
             create_rpg_rule(action, no_variables, at_start, [&](auto& heads) { urd::append(heads, running_literal.atom()); }, 1, context).first,
             &rule_to_action,
             program);
    add_effect_rules(action, durative.start(), at_start, 1, &rule_to_action, program, context);
    add_rule(action,
             create_rpg_rule(
                 action,
                 no_variables,
                 while_running,
                 [&](auto& heads) { urd::append(heads, create_binding_atom(action, run.ended, context)); },
                 1,
                 context)
                 .first,
             &rule_to_end,
             program);
    add_effect_rules(action, durative.end(), while_running, 1, &rule_to_end, program, context);
    for (const auto timed : durative.timed_effects())
        if (has_add(timed.effect()))
            add_rule(action,
                     create_effect_rule(
                         action,
                         timed.effect(),
                         [&](auto& conj_cond)
                         {
                             while_running(conj_cond);
                             append_delete_free_literals(timed.start_condition(), false, conj_cond);
                             append_delete_free_literals(timed.over_all_condition(), true, conj_cond);
                         },
                         0,
                         context)
                         .first,
                     nullptr,
                     program);
}

/// The rules of `action`'s snap-actions, each of cost 1 (RunPredicates): one per conditional effect, those of every
/// outcome of its choices too (all outcomes relaxed), each once, mapped to the action (`rule_to_action`; a durative
/// action's start) or to a durative action's end (`rule_to_end`) (translate_snap_actions).
void translate_action_to_rpg_rules(formalism::ActionVariantView<LiftedTag> action,
                                   const RPGProgram<LiftedTag>::RunPredicatesMapping& run_predicates,
                                   Program& program,
                                   GroundingContext& context,
                                   RuleToActionMapping& rule_to_action,
                                   RuleToActionMapping& rule_to_end)
{
    std::visit([&](auto concrete) { translate_snap_actions(action, concrete, run_predicates, program, context, rule_to_action, rule_to_end); },
               action.variant());
}

auto create_rpg_program(formalism::TaskView<LiftedTag> task,
                        RPGProgram<LiftedTag>::RuleToActionMapping& rule_to_action,
                        RPGProgram<LiftedTag>::RuleToActionMapping& rule_to_end,
                        RPGProgram<LiftedTag>::RunPredicatesMapping& run_predicates,
                        formalism::Repository& destination)
{
    auto builder = formalism::Builder();
    auto context = formalism::GroundingContext(builder, destination);
    auto program = formalism::checkout<formalism::Program<LiftedTag>>(builder);

    translate_task_symbols(task, *program);

    urd::assign(program->goal, create_delete_free_goal(task.goal(), context).first);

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

    for (const auto action : task.domain().actions())
        translate_action_to_rpg_rules(action, run_predicates, *program, context, rule_to_action, rule_to_end);

    return destination.insert(*program, builder).first;
}

auto create_rpg_datalog_program(const formalism::PlanningTask<LiftedTag>& planning_task,
                                CostMode cost_mode,
                                bool split_rules,
                                RPGProgram<LiftedTag>::RuleToActionMapping& rule_to_action,
                                RPGProgram<LiftedTag>::RuleToActionMapping& rule_to_end,
                                RPGProgram<LiftedTag>::RunPredicatesMapping& run_predicates,
                                datalog::RuleSplitting& rule_splitting)
{
    require_unit_cost(cost_mode);

    const auto task = planning_task.task();
    auto repository = layer_over(planning_task.repository());
    const auto program = create_rpg_program(task, rule_to_action, rule_to_end, run_predicates, *repository);
    auto result = LayeredProgram { program, std::move(repository) };

    if (split_rules)
    {
        // Each transform maps the rules of its source to its output: the actions follow their rules.
        const auto map_rules = [&](const datalog::RuleMapping& rules)
        {
            for (auto* mapping : { &rule_to_action, &rule_to_end })
            {
                auto mapped = RPGProgram<LiftedTag>::RuleToActionMapping {};
                for (const auto& [rule, actions] : *mapping)
                {
                    auto& mapped_actions = mapped[rules.at(rule)];
                    mapped_actions.insert(mapped_actions.end(), actions.begin(), actions.end());
                }
                *mapping = std::move(mapped);
            }
        };
        auto rules = datalog::RuleMapping {};
        result = transform(result, rules, decompose_static_literals_pass());
        map_rules(rules);
        result = transform(result,
                           rules,
                           [&](formalism::ProgramView<LiftedTag> source, formalism::Repository& destination, datalog::RuleMapping& output_rules)
                           {
                               const auto output = datalog::split_rules(source, destination, rule_splitting);
                               output_rules = rule_splitting.rules;
                               return output;
                           });
        map_rules(rules);
    }

    return datalog::Program<LiftedTag>(result.program, std::move(result.repository));
}

}

template<>
RPGProgram<LiftedTag>::RPGProgram(const formalism::PlanningTask<LiftedTag>& task, CostMode cost_mode, bool split_rules) :
    m_rule_to_action(),
    m_rule_to_end(),
    m_run_predicates(),
    m_rule_splitting(),
    m_datalog_program(create_rpg_datalog_program(task, cost_mode, split_rules, m_rule_to_action, m_rule_to_end, m_run_predicates, m_rule_splitting))
{
    // std::cout << m_datalog_program.program() << std::endl;
}

}
