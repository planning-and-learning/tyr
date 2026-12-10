// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/lifted/action.hpp"

#include "../common.hpp"
#include "../layered_program.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_builder.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/expression_properties.hpp"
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
#include "tyr/formalism/planning/durative_action_view.hpp"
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
#include <urd/elements/clone.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <variant>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{

/// Appends the literals and numeric constraints of the planning condition `condition` to a rule's body `conj_cond`: the
/// task's records.
void append_condition(formalism::ConjunctiveConditionView<LiftedTag> condition,
                      urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& conj_cond)
{
    for (const auto literal : condition.template literals<formalism::StaticTag>())
        urd::append(conj_cond.static_literals, literal);
    for (const auto literal : condition.template literals<formalism::FluentTag>())
        urd::append(conj_cond.fluent_literals, literal);
    for (const auto literal : condition.template literals<formalism::DerivedTag>())
        urd::append(conj_cond.derived_literals, literal);
    for (const auto numeric_constraint : condition.numeric_constraints())
        urd::append(conj_cond.numeric_constraints, numeric_constraint);
}

/// The body of the rule of the instantaneous action `action`: its precondition `start`.
template<formalism::InstantaneousActionRecordView V>
formalism::ConjunctiveConditionView<LiftedTag> applicability_body(V /*action*/,
                                                                  formalism::ConjunctiveConditionView<LiftedTag> start,
                                                                  formalism::Builder& /*builder*/,
                                                                  formalism::Repository& /*repository*/)
{ return start; }

/// The body of the rule of the durative action `action`: its start's condition `start`, the static literals of its
/// over-all and end conditions (no effect changes them: a start they rule out could never end), and its fluent over-all
/// literals whose predicate no start effect changes (right after the start they hold only where they hold now).
template<formalism::DurativeActionRecordView V>
formalism::ConjunctiveConditionView<LiftedTag>
applicability_body(V action, formalism::ConjunctiveConditionView<LiftedTag> start, formalism::Builder& builder, formalism::Repository& repository)
{
    auto body = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(builder);
    for (const auto variable : start.variables())
        urd::append(body->variables, variable);
    append_condition(start, *body);
    for (const auto later : { action.over_all(), action.end().condition() })
        for (const auto literal : later.template literals<formalism::StaticTag>())
            urd::append(body->static_literals, literal);
    auto touched = urd::Store<urd::set<urd::index<formalism::Predicate<formalism::FluentTag>>>> {};
    formalism::for_each_effect(action.start(),
                               [&](formalism::ConditionalEffectView<LiftedTag> effect, formalism::OutcomePath /*path*/)
                               {
                                   for (const auto literal : effect.effect().literals())
                                       touched.insert(literal.atom().predicate().index());
                               });
    for (const auto literal : action.over_all().template literals<formalism::FluentTag>())
        if (!touched.contains(literal.atom().predicate().index()))
            urd::append(body->fluent_literals, literal);
    return repository.insert(*body, builder).first;
}

auto create_action_program(formalism::TaskView<LiftedTag> task,
                           AppPredicateToActionMapping& predicate_to_actions,
                           ConditionalEffectToPredicateMapping& effect_to_predicate,
                           formalism::Repository& repository)
{
    auto builder = formalism::Builder();
    auto context = formalism::GroundingContext(builder, repository);
    auto program = formalism::checkout<formalism::Program<LiftedTag>>(builder);

    translate_task_symbols(task, *program);

    for (const auto action : task.domain().actions())
    {
        const auto applicability_predicate = create_applicability_predicate(action, context).first;

        [[maybe_unused]] const auto [it, inserted] = predicate_to_actions.emplace(applicability_predicate, action);
        assert(inserted);

        urd::append(program->derived_predicates, applicability_predicate);

        // The action's rule: its body is the action's precondition; a durative action's also holds the static literals of
        // its over-all and end conditions, which no effect changes: a start they rule out could never end (can_end), so
        // its binding is not listed.
        auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(builder);
        for (const auto variable : formalism::variables_of(action))
            urd::append(rule->variables, variable);
        const auto start = formalism::condition_of(action);
        rule->body = std::visit([&](auto concrete) { return applicability_body(concrete, start, builder, repository); }, action.variant());
        urd::append(rule->derived_heads, create_applicability_atom(action, context).first);
        urd::append(program->rules, repository.insert(*rule, builder).first);

        // A rule per conditional effect with variables or a condition, those of every outcome of the action's choices too, each
        // once: its atoms are the bindings for which the effect fires.
        const auto visit_effect = [&](formalism::ConditionalEffectView<LiftedTag> cond_eff)
        {
            // An effect without variables and condition fires with its action.
            if ((cond_eff.variables().empty() && cond_eff.condition().empty()) || effect_to_predicate.contains(std::pair(action, cond_eff)))
                return;
            const auto condition = cond_eff.condition();

            auto effect_predicate = formalism::checkout<formalism::Predicate<formalism::DerivedTag>>(builder);
            effect_predicate->name = create_triggered_name(action, cond_eff);
            effect_predicate->arity = action.arity() + cond_eff.arity();
            const auto new_effect_predicate = repository.insert(*effect_predicate, builder).first;
            urd::append(program->derived_predicates, new_effect_predicate);

            auto effect_rule = formalism::checkout<formalism::Rule<LiftedTag>>(builder);
            auto effect_condition = formalism::checkout<formalism::ConjunctiveCondition<LiftedTag>>(builder);
            for (const auto variable : formalism::variables_of(action))
                urd::append(effect_condition->variables, variable);
            for (const auto variable : cond_eff.variables())
                urd::append(effect_condition->variables, variable);
            effect_rule->variables = effect_condition->variables;
            append_condition(formalism::condition_of(action), *effect_condition);
            append_condition(condition, *effect_condition);
            effect_rule->body = repository.insert(*effect_condition, builder).first;

            auto effect_parameters = formalism::checkout<formalism::Parameters>(builder);
            effect_parameters->variables = effect_condition->variables;
            auto effect_atom = formalism::checkout<formalism::Atom<LiftedTag, formalism::DerivedTag>>(builder);
            effect_atom->parameters = repository.insert(*effect_parameters, builder).first;
            effect_atom->predicate = new_effect_predicate;
            for (ygg::uint_t i = 0; i < new_effect_predicate.arity(); ++i)
                urd::assign(effect_atom->terms.emplace_back(), formalism::Term(formalism::ParameterPosition(i)));
            urd::append(effect_rule->derived_heads, repository.insert(*effect_atom, builder).first);

            urd::append(program->rules, repository.insert(*effect_rule, builder).first);
            effect_to_predicate.emplace(std::pair(action, cond_eff), new_effect_predicate);
        };
        formalism::for_each_effect(action, [&](auto effect, formalism::OutcomePath /*path*/) { visit_effect(effect); });
    }

    return repository.insert(*program, builder).first;
}

auto create_action_datalog_program(const formalism::PlanningTask<LiftedTag>& planning_task,
                                   AppPredicateToActionMapping& mapping,
                                   ApplicableActionProgram::SchemaPrograms& schema_programs,
                                   ConditionalEffectToPredicateMapping& effect_to_predicate)
{
    const auto task = planning_task.task();
    auto source_repository = layer_over(planning_task.repository());
    const auto source_program = create_action_program(task, mapping, effect_to_predicate, *source_repository);

    auto rules = datalog::RuleMapping {};
    const auto result = transform(LayeredProgram { source_program, std::move(source_repository) }, rules, decompose_static_literals_pass());
    const auto program = result.program;
    auto repository = result.repository;
    auto builder = formalism::Builder {};

    // A program per action schema with the rules that derive its applicability predicate and the predicates of its effects.
    auto rule_of = urd::Store<urd::map<formalism::PredicateView<formalism::DerivedTag>, urd::index<formalism::Rule<LiftedTag>>>> {};
    for (const auto rule : program.rules())
        rule_of.emplace(rule.derived_heads().front().predicate(), rule.index());
    auto schema = formalism::checkout<formalism::Program<LiftedTag>>(builder);
    formalism::list_except_rules(program, *schema);
    for (const auto& [predicate, action] : mapping)
    {
        schema->rules.clear();
        urd::append(schema->rules, repository->view(rule_of.at(predicate)));
        auto seen = urd::Store<urd::set<formalism::PredicateView<formalism::DerivedTag>>> {};
        const auto visit_effect = [&](formalism::ConditionalEffectView<LiftedTag> effect)
        {
            if (const auto it = effect_to_predicate.find(std::pair(action, effect)); it != effect_to_predicate.end() && seen.insert(it->second).second)
                urd::append(schema->rules, repository->view(rule_of.at(it->second)));
        };
        formalism::for_each_effect(action, [&](auto effect, formalism::OutcomePath /*path*/) { visit_effect(effect); });
        schema_programs.try_emplace(action, repository->insert(*schema, builder).first);
    }
    return datalog::Program<LiftedTag>(program, std::move(repository));
}
}

ApplicableActionProgram::SchemaProgram::SchemaProgram(formalism::ProgramView<LiftedTag> program_) :
    program(program_),
    inputs(),
    strata(formalism::analysis::compute_rule_stratification(program)),
    listeners(formalism::analysis::compute_listeners(strata, program.context()))
{
    const auto rules = program.rules();
    const auto reads_predicate = [&]<typename F>(formalism::PredicateView<F> predicate)
    {
        // Negative literals also need the complete relation to check absence.
        return std::ranges::any_of(
            rules,
            [&](auto rule)
            { return std::ranges::any_of(rule.body().template literals<F>(), [&](auto literal) { return literal.atom().predicate() == predicate; }); });
    };
    // The program lists the task's fluent and derived predicates (and its own derived ones, which no state holds).
    for (const auto predicate : program.predicates<formalism::FluentTag>())
        if (reads_predicate(predicate))
            inputs.fluent_predicates.insert(predicate);
    for (const auto predicate : program.predicates<formalism::DerivedTag>())
        if (reads_predicate(predicate))
            inputs.derived_predicates.insert(predicate);

    for (const auto rule : rules)
    {
        auto function_reads = urd::Store<urd::set<formalism::FunctionTermView<LiftedTag, formalism::FluentTag>>> {};
        formalism::collect_reads(rule.body(), function_reads);
        for (const auto function : program.functions<formalism::FluentTag>())
            if (std::ranges::any_of(function_reads, [&](auto term) { return term.function() == function; }))
                inputs.fluent_functions.insert(function);
    }
}

ApplicableActionProgram::ApplicableActionProgram(const formalism::PlanningTask<LiftedTag>& task) :
    m_predicate_to_actions(),
    m_schema_programs(),
    m_conditional_effect_to_predicate(),
    m_datalog_program(create_action_datalog_program(task, m_predicate_to_actions, m_schema_programs, m_conditional_effect_to_predicate))
{
    // std::cout << m_datalog_program.program() << std::endl;
}

const AppPredicateToActionMapping& ApplicableActionProgram::predicate_to_action_mapping() const noexcept { return m_predicate_to_actions; }

const ApplicableActionProgram::SchemaPrograms& ApplicableActionProgram::schema_programs() const noexcept { return m_schema_programs; }

const ConditionalEffectToPredicateMapping& ApplicableActionProgram::conditional_effect_to_predicate_mapping() const noexcept
{ return m_conditional_effect_to_predicate; }

datalog::Program<LiftedTag>& ApplicableActionProgram::datalog_program() noexcept { return m_datalog_program; }

const datalog::Program<LiftedTag>& ApplicableActionProgram::datalog_program() const noexcept { return m_datalog_program; }

const datalog::ConstProgramWorkspace<LiftedTag>& ApplicableActionProgram::const_program_workspace() const noexcept
{ return m_datalog_program.const_program_workspace(); }
}
