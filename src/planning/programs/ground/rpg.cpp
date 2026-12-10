// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/rpg.hpp"

#include "../common.hpp"
#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/static_rule_filter.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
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
#include <stdexcept>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{
struct GroundProgramBuildContext
{
    formalism::Builder builder;
    formalism::GroundingContext<formalism::Builder, formalism::Repository> grounding_context;
    urd::handle<urd::builder<formalism::Program<GroundTag>, formalism::Repository>> program;

    explicit GroundProgramBuildContext(formalism::Repository& repository) :
        builder(),
        grounding_context(builder, repository),
        program(formalism::checkout<formalism::Program<GroundTag>>(builder))
    {
    }
};

void fill_delete_free_condition(formalism::ConjunctiveConditionView<GroundTag> condition,
                                GroundProgramBuildContext& context,
                                urd::builder<formalism::RuleBody<GroundTag>, formalism::Repository>& result)
{
    for (const auto fact : condition.template facts<formalism::PositiveTag>())
        if (const auto literal = create_fact_literal(fact, true, context.grounding_context);
            literal
            && std::ranges::find(result.fluent_literals, urd::child<formalism::Literal<GroundTag, formalism::FluentTag>, formalism::Repository>(literal->index()))
                   == result.fluent_literals.end())
            urd::append(result.fluent_literals, *literal);
}

formalism::RuleBodyView<GroundTag> create_delete_free_condition(formalism::ConjunctiveConditionView<GroundTag> condition, GroundProgramBuildContext& context)
{
    auto result = formalism::checkout<formalism::RuleBody<GroundTag>>(context.builder);
    fill_delete_free_condition(condition, context, *result);

    return context.grounding_context.destination().insert(*result, context.builder).first;
}

/// Identical rules are one rule: the second is not inserted.
std::pair<formalism::RuleView<GroundTag>, bool>
create_ground_atom_rule(formalism::RuleBodyView<GroundTag> body,
                        const urd::Store<urd::sequence<urd::index<formalism::Atom<GroundTag, formalism::FluentTag>>>, urd::flat>& heads,
                        GroundProgramBuildContext& context,
                        ygg::float_t cost = 0)
{
    auto rule = formalism::checkout<formalism::Rule<GroundTag>>(context.builder);
    rule->body = body;
    urd::assign(rule->fluent_heads, heads);
    rule->cost = cost;
    return context.grounding_context.destination().insert(*rule, context.builder);
}

/// The rule of `cond_eff`: its added atoms where the effect's condition and what `append_parts` appends hold
/// (delete-free), at `cost`; none for an effect that adds none.
template<typename AppendParts>
std::optional<std::pair<formalism::RuleView<GroundTag>, bool>>
create_effect_rule(formalism::ConditionalEffectView<GroundTag> cond_eff, AppendParts append_parts, ygg::float_t cost, GroundProgramBuildContext& context)
{
    auto heads = urd::Store<urd::sequence<urd::index<formalism::Atom<GroundTag, formalism::FluentTag>>>, urd::flat> {};
    for (const auto fact : cond_eff.effect().facts<formalism::PositiveTag>())
        if (const auto atom = fact.atom())
            heads.push_back(atom->index());
    if (heads.empty())
        return std::nullopt;
    auto body = formalism::checkout<formalism::RuleBody<GroundTag>>(context.builder);
    append_parts(*body);
    fill_delete_free_condition(cond_eff.condition(), context, *body);
    return create_ground_atom_rule(context.grounding_context.destination().insert(*body, context.builder).first, heads, context, cost);
}

/// What a durative action needs after its start (for its end and timed effects, beside its running fact): its over-all
/// and end conditions.
template<typename DurativeAction>
void append_after_start(DurativeAction durative_action, GroundProgramBuildContext& context, urd::builder<formalism::RuleBody<GroundTag>, formalism::Repository>& body)
{
    fill_delete_free_condition(durative_action.over_all(), context, body);
    fill_delete_free_condition(durative_action.end().condition(), context, body);
}

/// The literal of `predicate` (a RunPredicates') over the binding of the ground durative action `action`.
formalism::LiteralView<GroundTag, formalism::FluentTag>
create_binding_literal(formalism::ActionVariantView<GroundTag> action, formalism::PredicateView<formalism::FluentTag> predicate, GroundProgramBuildContext& context)
{
    auto& repository = context.grounding_context.destination();
    auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::FluentTag>>(context.builder);
    atom->row = binding_row(predicate, formalism::row_of(action), context.builder, repository);
    auto literal = formalism::checkout<formalism::Literal<GroundTag, formalism::FluentTag>>(context.builder);
    literal->polarity = true;
    literal->atom = repository.insert(*atom, context.builder).first;
    return repository.insert(*literal, context.builder).first;
}

using RuleToActionMapping = RPGProgram<GroundTag>::RuleToActionMapping;
using Program = urd::builder<formalism::Program<GroundTag>, formalism::Repository>;

/// Adds `rule` to `program` (where it is new) and maps it to `action` in `mapping` (none: an unmapped rule).
void add_rule(formalism::ActionVariantView<GroundTag> action,
              const std::pair<formalism::RuleView<GroundTag>, bool>& rule,
              RuleToActionMapping* mapping,
              Program& program)
{
    if (rule.second)
        urd::append(program.rules, rule.first);
    if (mapping != nullptr)
        (*mapping)[rule.first.index()].push_back(action);
}

/// Adds the rules of the effects of `root` (each once: outcomes may share an effect), where what `append_parts` appends
/// holds, at `cost`, mapped to `action` in `mapping`.
template<typename Root, typename AppendParts>
void add_effect_rules(formalism::ActionVariantView<GroundTag> action,
                      Root root,
                      AppendParts append_parts,
                      ygg::float_t cost,
                      RuleToActionMapping* mapping,
                      Program& program,
                      GroundProgramBuildContext& context)
{
    auto seen = urd::Store<urd::set<formalism::ConditionalEffectView<GroundTag>>> {};
    formalism::for_each_effect(root,
                               [&](formalism::ConditionalEffectView<GroundTag> effect, formalism::OutcomePath /*path*/)
                               {
                                   if (!seen.insert(effect).second)
                                       return;
                                   if (const auto rule = create_effect_rule(effect, append_parts, cost, context))
                                       add_rule(action, *rule, mapping, program);
                               });
}

/// Adds the rule deriving `literal`'s atom where what `append_parts` appends holds, at cost 1, mapped to `action` in
/// `mapping`.
template<typename AppendParts>
void add_fact_rule(formalism::ActionVariantView<GroundTag> action,
                   formalism::LiteralView<GroundTag, formalism::FluentTag> literal,
                   AppendParts append_parts,
                   RuleToActionMapping& mapping,
                   Program& program,
                   GroundProgramBuildContext& context)
{
    auto body = formalism::checkout<formalism::RuleBody<GroundTag>>(context.builder);
    append_parts(*body);
    auto heads = urd::Store<urd::sequence<urd::index<formalism::Atom<GroundTag, formalism::FluentTag>>>, urd::flat> {};
    heads.push_back(literal.atom().index());
    add_rule(action,
             create_ground_atom_rule(context.grounding_context.destination().insert(*body, context.builder).first, heads, context, 1),
             &mapping,
             program);
}

/// The rules of the instantaneous action `action` (`instantaneous`): one per conditional effect, where its condition
/// holds, mapped to it (`rule_to_action`).
template<formalism::InstantaneousActionRecordView V>
void translate_snap_actions(formalism::ActionVariantView<GroundTag> action,
                            V instantaneous,
                            const RPGProgram<GroundTag>::RunPredicatesMapping& /*run_predicates*/,
                            Program& program,
                            GroundProgramBuildContext& context,
                            RuleToActionMapping& rule_to_action,
                            RuleToActionMapping& /*rule_to_end*/)
{
    add_effect_rules(
        action,
        instantaneous,
        [&](auto& body) { fill_delete_free_condition(formalism::condition_of(action), context, body); },
        1,
        &rule_to_action,
        program,
        context);
}

/// The rules of the durative action `action` (`durative`). Its start derives its running fact (`run_predicates`') and
/// its start effects from its start's condition, bound as strongly as its later conditions allow: also the over-all
/// facts no start effect adds (right after the start they hold only where they held before); mapped to it
/// (`rule_to_action`). Its end derives its ended fact and its end effects from its running fact and its over-all and end
/// conditions (append_after_start; its start's condition held at the start, not necessarily now); mapped to it
/// (`rule_to_end`). Its timed effects fire where it runs, at no cost (no snap-action), also on their over-all part.
template<formalism::DurativeActionRecordView V>
void translate_snap_actions(formalism::ActionVariantView<GroundTag> action,
                            V durative,
                            const RPGProgram<GroundTag>::RunPredicatesMapping& run_predicates,
                            Program& program,
                            GroundProgramBuildContext& context,
                            RuleToActionMapping& rule_to_action,
                            RuleToActionMapping& rule_to_end)
{
    const auto& run = run_predicates.at(formalism::row_of(action).relation().index());
    auto added = urd::Store<urd::set<urd::index<formalism::Atom<GroundTag, formalism::FluentTag>>>> {};
    formalism::for_each_effect(durative.start(),
                               [&](formalism::ConditionalEffectView<GroundTag> effect, formalism::OutcomePath /*path*/)
                               {
                                   for (const auto fact : effect.effect().facts<formalism::PositiveTag>())
                                       if (const auto atom = fact.atom())
                                           added.insert(atom->index());
                               });
    const auto at_start = [&](auto& body)
    {
        fill_delete_free_condition(formalism::condition_of(action), context, body);
        for (const auto fact : durative.over_all().template facts<formalism::PositiveTag>())
            if (const auto atom = fact.atom(); atom && !added.contains(atom->index()))
                if (const auto literal = create_fact_literal(fact, true, context.grounding_context);
                    literal
                    && std::ranges::find(body.fluent_literals,
                                         urd::child<formalism::Literal<GroundTag, formalism::FluentTag>, formalism::Repository>(literal->index()))
                           == body.fluent_literals.end())
                    urd::append(body.fluent_literals, *literal);
    };
    const auto running = create_binding_literal(action, run.running, context);
    const auto while_running = [&](auto& body)
    {
        urd::append(body.fluent_literals, running);
        append_after_start(durative, context, body);
    };

    add_fact_rule(action, running, at_start, rule_to_action, program, context);
    add_effect_rules(action, durative.start(), at_start, 1, &rule_to_action, program, context);
    add_fact_rule(action, create_binding_literal(action, run.ended, context), while_running, rule_to_end, program, context);
    add_effect_rules(action, durative.end(), while_running, 1, &rule_to_end, program, context);
    for (const auto timed : durative.timed_effects())
        if (const auto rule = create_effect_rule(
                timed.effect(),
                [&](auto& body)
                {
                    while_running(body);
                    fill_delete_free_condition(timed.over_all_condition(), context, body);
                },
                0,
                context))
            add_rule(action, *rule, nullptr, program);
}

/// The rules of `action`'s snap-actions, each of cost 1 (RunPredicates): one per conditional effect, those of every
/// outcome of its choices too (all outcomes relaxed), each once, mapped to the action (`rule_to_action`; a durative
/// action's start) or to a durative action's end (`rule_to_end`) (translate_snap_actions); its body has no intermediate
/// applicability atom, so an applicable action fires once per effect.
void translate_action_to_delete_free_rules(formalism::ActionVariantView<GroundTag> action,
                                           const RPGProgram<GroundTag>::RunPredicatesMapping& run_predicates,
                                           Program& program,
                                           GroundProgramBuildContext& context,
                                           RuleToActionMapping& rule_to_action,
                                           RuleToActionMapping& rule_to_end)
{
    std::visit([&](auto concrete) { translate_snap_actions(action, concrete, run_predicates, program, context, rule_to_action, rule_to_end); },
               action.variant());
}

formalism::ProgramView<GroundTag>
create_rpg_ground_program(formalism::TaskView<GroundTag> task,
                          RPGProgram<GroundTag>::RuleToActionMapping& rule_to_action,
                          RPGProgram<GroundTag>::RuleToActionMapping& rule_to_end,
                          RPGProgram<GroundTag>::RunPredicatesMapping& run_predicates,
                          formalism::Repository& repository)
{
    auto context = GroundProgramBuildContext(repository);

    translate_task_symbols(task, *context.program);
    // The atoms of the fluent facts too, each once.
    auto fluent_atoms = urd::Store<urd::set<formalism::AtomView<GroundTag, formalism::FluentTag>>> {};
    for (const auto atom : task.atoms<formalism::FluentTag>())
        fluent_atoms.insert(atom);
    for (const auto fact : task.fluent_facts())
        if (const auto atom = fact.atom(); atom && fluent_atoms.insert(*atom).second)
            urd::append(context.program->fluent_atoms, *atom);

    urd::assign(context.program->goal, create_delete_free_condition(task.goal(), context));

    for (const auto action : task.domain().actions())
        if (formalism::is_durative(action))
        {
            const auto run = create_run_predicates(action, context.grounding_context);
            for (const auto predicate : { run.running, run.ended })
            {
                assert(predicate.index().value == context.program->fluent_predicates.size());
                urd::append(context.program->fluent_predicates, predicate);
            }
            run_predicates[action.index()] = run;
        }

    for (const auto action : task.ground_actions())
        translate_action_to_delete_free_rules(action, run_predicates, *context.program, context, rule_to_action, rule_to_end);

    return repository.insert(*context.program, context.builder).first;
}

/// The actions of the rules the static rule filter keeps: the filter's layer holds the source's rules as they are.
void filter_rule_to_action(const RPGProgram<GroundTag>::RuleToActionMapping& source_mapping,
                           RPGProgram<GroundTag>::RuleToActionMapping& result_mapping,
                           const formalism::Repository& source_repository,
                           const datalog::FactSets& fact_sets)
{
    for (const auto& [source_index, actions] : source_mapping)
        if (datalog::is_statically_applicable(urd::resolve(source_index, source_repository), fact_sets))
            result_mapping[source_index].insert(result_mapping[source_index].end(), actions.begin(), actions.end());
}

datalog::Program<GroundTag>
create_rpg_datalog_program(const formalism::PlanningTask<GroundTag>& planning_task,
                           CostMode cost_mode,
                           RPGProgram<GroundTag>::RuleToActionMapping& rule_to_action,
                           RPGProgram<GroundTag>::RuleToActionMapping& rule_to_end,
                           RPGProgram<GroundTag>::RunPredicatesMapping& run_predicates)
{
    require_unit_cost(cost_mode);

    const auto task = planning_task.task();
    auto source_repository = layer_over(planning_task.repository());
    auto source_rule_to_action = RPGProgram<GroundTag>::RuleToActionMapping {};
    auto source_rule_to_end = RPGProgram<GroundTag>::RuleToActionMapping {};
    const auto source_program = create_rpg_ground_program(task, source_rule_to_action, source_rule_to_end, run_predicates, *source_repository);
    const auto source_static_fact_sets = datalog::TaggedFactSets<formalism::StaticTag>(source_program.predicates<formalism::StaticTag>(),
                                                                                       source_program.functions<formalism::StaticTag>(),
                                                                                       source_program.atoms<formalism::StaticTag>(),
                                                                                       source_program.fterm_values<formalism::StaticTag>(),
                                                                                       source_program.context());
    auto source_mutable_fact_sets = datalog::MutableFactSets(source_program, source_program.context());
    datalog::insert_program_facts(source_mutable_fact_sets, source_program);
    const auto source_fact_sets = datalog::FactSets { source_static_fact_sets, source_mutable_fact_sets };

    auto repository = layer_over(source_repository);
    const auto program = datalog::remove_statically_inapplicable_rules(source_program, *repository);
    filter_rule_to_action(source_rule_to_action, rule_to_action, *source_repository, source_fact_sets);
    filter_rule_to_action(source_rule_to_end, rule_to_end, *source_repository, source_fact_sets);
    return datalog::Program<GroundTag>(program, std::move(repository));
}

}  // namespace

template<>
RPGProgram<GroundTag>::RPGProgram(const formalism::PlanningTask<GroundTag>& task, CostMode cost_mode, bool) :
    m_rule_to_action(),
    m_rule_to_end(),
    m_run_predicates(),
    m_datalog_program(create_rpg_datalog_program(task, cost_mode, m_rule_to_action, m_rule_to_end, m_run_predicates))
{
}

}  // namespace tyr::planning
