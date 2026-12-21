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
#include "tyr/formalism/planning/effect_binder.hpp"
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
#include <concepts>
#include <optional>
#include <type_traits>
#include <urd/elements/clone.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{

/// Appends the literals and numeric constraints of the planning condition `condition` to a rule's body `conj_cond`: the
/// task's records.
void append_condition(formalism::ConjunctiveConditionView<LiftedTag> condition,
                      urd::builder<formalism::ConjunctiveCondition<LiftedTag>, formalism::Repository>& conj_cond,
                      formalism::Builder& builder)
{
    for (const auto literal : condition.template literals<formalism::StaticTag>())
        urd::append(urd::builder_of(conj_cond.static_literals, builder).elements, urd::record(literal));
    for (const auto literal : condition.template literals<formalism::FluentTag>())
        urd::append(urd::builder_of(conj_cond.fluent_literals, builder).elements, urd::record(literal));
    for (const auto literal : condition.template literals<formalism::DerivedTag>())
        urd::append(urd::builder_of(conj_cond.derived_literals, builder).elements, urd::record(literal));
    for (const auto numeric_constraint : condition.numeric_constraints())
        urd::append(urd::builder_of(conj_cond.numeric_constraints, builder).elements, numeric_constraint);
}

/// The body of the rule of the instantaneous action `action`: its precondition `start`.
template<formalism::InstantaneousActionRecordView V>
formalism::ConjunctiveConditionView<LiftedTag>
applicability_body(V /*action*/, formalism::ConjunctiveConditionView<LiftedTag> start, formalism::Builder& /*builder*/, formalism::Repository& /*repository*/)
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
    append_condition(start, *body, builder);
    for (const auto later : { action.over_all(), action.end().condition() })
        for (const auto literal : later.template literals<formalism::StaticTag>())
            urd::append(urd::builder_of(body->static_literals, builder).elements, urd::record(literal));
    auto touched = urd::Store<urd::set<urd::index<formalism::Predicate<formalism::FluentTag>>>> {};
    formalism::for_each_effect(action.start(),
                               [&](formalism::ConditionalEffectView<LiftedTag> effect, formalism::OutcomePath /*path*/)
                               {
                                   for (const auto literal : effect.effect().literals())
                                       touched.insert(literal.atom().predicate().index());
                               });
    for (const auto literal : action.over_all().template literals<formalism::FluentTag>())
        if (!touched.contains(literal.atom().predicate().index()))
            urd::append(urd::builder_of(body->fluent_literals, builder).elements, urd::record(literal));
    return repository.insert(*body, builder).first;
}

/// Records in `mapped` what `root` (an instantaneous action, or an outcome of a choice) applies, nested as its choices
/// nest, each effect with variables or a condition with its rule `rule_of(effect)`.
template<typename Root, typename RuleOf, typename Mapped>
void map_effects(Root root, RuleOf& rule_of, Mapped& mapped)
{
    for (const auto effect : root.effects())
    {
        if (effect.is_unconditional())
            mapped.unconditional.push_back(effect);
        else
            mapped.conditional.push_back(MappingConditionalEffect { effect, rule_of(effect) });
    }
    if constexpr (requires { root.choices(); })  // a deterministic action has none
        for (const auto nature : root.choices())
            urd::visit_view(nature,
                            [&]<typename Choice>(Choice choice)
                            {
                                auto outcomes = urd::Store<urd::sequence<MappingOutcome>> {};
                                for (const auto outcome : choice.outcomes())
                                    map_effects(outcome, rule_of, outcomes.emplace_back());
                                const auto arity = formalism::binding_arity(choice);
                                if constexpr (formalism::is_probabilistic_effect_record<urd::view_kind_t<Choice>>)
                                {
                                    auto probabilistic = MappingProbabilistic { arity, std::move(outcomes), {} };
                                    for (const auto probability : choice.probabilities())
                                        probabilistic.probabilities.push_back(probability);
                                    mapped.choices.emplace_back(std::move(probabilistic));
                                }
                                else
                                    mapped.choices.emplace_back(MappingOneOf { arity, std::move(outcomes) });
                            });
}

template<formalism::InstantaneousActionRecordView V, typename RuleOf>
std::variant<MappingAction, MappingDurativeAction> map_action(V action, RuleOf& rule_of)
{
    auto mapped = MappingAction {};
    map_effects(action, rule_of, mapped);
    return mapped;
}

template<formalism::DurativeActionRecordView V, typename RuleOf>
std::variant<MappingAction, MappingDurativeAction> map_action(V action, RuleOf& rule_of)
{
    auto mapped = MappingDurativeAction {};
    map_effects(action.start(), rule_of, mapped.start);
    map_effects(action.end(), rule_of, mapped.end);
    for (const auto timed : action.timed_effects())
        mapped.timed_effects.push_back(MappingTimedEffect { MappingConditionalEffect { timed.effect(), rule_of(timed.effect()) } });
    return mapped;
}

/// Calls `f` with the rule of each conditional effect with one and each timed effect of `node`, as they nest in it.
template<typename Node, typename F>
void for_each_effect_rule(Node& node, F& f)
{
    using Kind = std::remove_const_t<Node>;
    if constexpr (std::same_as<Kind, MappingActionVariant>)
        std::visit([&]<typename Action>(Action& action) { for_each_effect_rule(action, f); }, node.action);
    else if constexpr (std::same_as<Kind, MappingDurativeAction>)
    {
        for_each_effect_rule(node.start, f);
        for_each_effect_rule(node.end, f);
        for (auto& timed : node.timed_effects)
            f(timed.effect.rule);
    }
    else
    {
        for (auto& effect : node.conditional)
            f(effect.rule);
        for (auto& choice : node.choices)
            std::visit(
                [&](auto& alternative)
                {
                    for (auto& outcome : alternative.outcomes)
                        for_each_effect_rule(outcome, f);
                },
                choice);
    }
}

auto create_action_program(formalism::TaskView<LiftedTag> task,
                           MappingActions& actions,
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
        rule->cost = constant_cost<LiftedTag>(0, context);
        for (const auto variable : formalism::variables_of(action))
            urd::append(rule->variables, variable);
        const auto start = formalism::condition_of(action);
        rule->body = std::visit([&](auto concrete) { return applicability_body(concrete, start, builder, repository); }, action.variant());
        urd::append(rule->derived_heads, create_applicability_atom(action, context).first);
        const auto applicability_rule = repository.insert(*rule, builder).first;
        urd::append(program->rules, applicability_rule);

        // A rule per conditional effect with variables or a condition, those of every outcome of the action's choices too,
        // and per timed effect, each once: its atoms are the bindings for which the effect fires.
        auto rules = urd::Store<urd::map<formalism::ConditionalEffectView<LiftedTag>, formalism::RuleView<LiftedTag>>> {};
        const auto rule_of = [&](formalism::ConditionalEffectView<LiftedTag> cond_eff) -> formalism::RuleView<LiftedTag>
        {
            if (const auto it = rules.find(cond_eff); it != rules.end())
                return it->second;
            const auto condition = cond_eff.condition();

            auto effect_predicate = formalism::checkout<formalism::Predicate<formalism::DerivedTag>>(builder);
            effect_predicate->name = create_triggered_name(action, cond_eff);
            effect_predicate->arity = action.arity() + cond_eff.arity();
            const auto new_effect_predicate = repository.insert(*effect_predicate, builder).first;
            urd::append(program->derived_predicates, new_effect_predicate);

            auto effect_rule = formalism::checkout<formalism::Rule<LiftedTag>>(builder);

            effect_rule->cost = constant_cost<LiftedTag>(0, context);
            auto& effect_condition = urd::builder_of(effect_rule->body, builder);
            for (const auto variable : formalism::variables_of(action))
                urd::append(effect_condition.variables, variable);
            for (const auto variable : cond_eff.variables())
                urd::append(effect_condition.variables, variable);
            effect_rule->variables = effect_condition.variables;
            append_condition(formalism::condition_of(action), effect_condition, builder);
            append_condition(condition, effect_condition, builder);

            auto effect_atom = formalism::checkout<formalism::Atom<LiftedTag, formalism::DerivedTag>>(builder);
            urd::builder_of(effect_atom->parameters, builder).variables = effect_condition.variables;
            effect_atom->predicate = new_effect_predicate;
            for (ygg::uint_t i = 0; i < new_effect_predicate.arity(); ++i)
                urd::assign(effect_atom->terms.emplace_back(), formalism::Term(formalism::ParameterPosition(i)));
            urd::append(effect_rule->derived_heads, repository.insert(*effect_atom, builder).first);

            const auto new_effect_rule = repository.insert(*effect_rule, builder).first;
            urd::append(program->rules, new_effect_rule);
            effect_to_predicate.emplace(std::pair(action, cond_eff), new_effect_predicate);
            rules.emplace(cond_eff, new_effect_rule);
            return new_effect_rule;
        };
        actions.emplace(action,
                        MappingActionVariant { applicability_predicate,
                                               applicability_rule,
                                               std::visit([&]<typename V>(V concrete) { return map_action(concrete, rule_of); }, action.variant()) });
    }

    return repository.insert(*program, builder).first;
}

auto create_action_datalog_program(const formalism::PlanningTask<LiftedTag>& planning_task,
                                   MappingActions& actions,
                                   AppPredicateToActionMapping& mapping,
                                   ApplicableActionProgram::SchemaPrograms& schema_programs,
                                   std::optional<ApplicableActionProgram::SchemaProgram>& applicability_program,
                                   ConditionalEffectToPredicateMapping& effect_to_predicate)
{
    const auto task = planning_task.task();
    auto source_repository = layer_over(planning_task.repository());
    const auto source_program = create_action_program(task, actions, mapping, effect_to_predicate, *source_repository);

    auto rules = datalog::RuleMapping {};
    const auto result = transform(LayeredProgram { source_program, std::move(source_repository) }, rules, decompose_static_literals_pass());
    const auto program = result.program;
    auto repository = result.repository;
    auto builder = formalism::Builder {};

    // The actions in the order of their rules in the transformed program, which the readout iterates in, their effect rules
    // those of the transformed program.
    auto remap = [&](formalism::RuleView<LiftedTag>& rule) { rule = repository->view(rules.at(rule.index())); };
    auto ordered = MappingActions {};
    for (const auto rule : program.rules())
        if (const auto it = mapping.find(rule.derived_heads().front().predicate()); it != mapping.end())
        {
            auto mapped = actions.at(it->second);
            mapped.rule = rule;
            for_each_effect_rule(mapped, remap);
            ordered.emplace(it->second, std::move(mapped));
        }
    actions = std::move(ordered);

    // A program per action schema with the rule of its applicability predicate, and one with those of all actions: the
    // effect rules are not evaluated, they are queried per applicable binding (datalog::Stepper). A schema's state holds
    // what its effect rules read too.
    auto schema = formalism::checkout<formalism::Program<LiftedTag>>(builder);
    formalism::list_except_rules(program, *schema);
    auto reads = formalism::checkout<formalism::Program<LiftedTag>>(builder);
    formalism::list_except_rules(program, *reads);
    auto applicability = formalism::checkout<formalism::Program<LiftedTag>>(builder);
    formalism::list_except_rules(program, *applicability);
    for (const auto& [action, mapped] : actions)
    {
        const auto rule = mapped.rule;
        schema->rules.clear();
        urd::append(schema->rules, rule);
        reads->rules.clear();
        urd::append(reads->rules, rule);
        auto append_effect_rule = [&](formalism::RuleView<LiftedTag> effect_rule) { urd::append(reads->rules, effect_rule); };
        for_each_effect_rule(mapped, append_effect_rule);
        urd::append(applicability->rules, rule);
        schema_programs.try_emplace(action, repository->insert(*schema, builder).first, repository->insert(*reads, builder).first);
    }
    applicability_program.emplace(repository->insert(*applicability, builder).first, program);
    return datalog::Program<LiftedTag>(program, std::move(repository));
}
}

ApplicableActionProgram::SchemaProgram::SchemaProgram(formalism::ProgramView<LiftedTag> program_, formalism::ProgramView<LiftedTag> reads) :
    program(program_),
    inputs(),
    strata(formalism::analysis::compute_rule_stratification(program)),
    listeners(formalism::analysis::compute_listeners(strata, program.context()))
{
    const auto rules = reads.rules();
    const auto reads_predicate = [&]<typename F>(formalism::PredicateView<F> predicate)
    {
        // Negative literals also need the complete relation to check absence.
        return std::ranges::any_of(
            rules,
            [&](auto rule)
            { return std::ranges::any_of(rule.body().template literals<F>(), [&](const auto& literal) { return literal.atom().predicate() == predicate; }); });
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
    m_actions(),
    m_predicate_to_actions(),
    m_schema_programs(),
    m_applicability_program(),
    m_conditional_effect_to_predicate(),
    m_datalog_program(
        create_action_datalog_program(task, m_actions, m_predicate_to_actions, m_schema_programs, m_applicability_program, m_conditional_effect_to_predicate))
{
    // std::cout << m_datalog_program.program() << std::endl;
}

const MappingActions& ApplicableActionProgram::actions() const noexcept { return m_actions; }

const AppPredicateToActionMapping& ApplicableActionProgram::predicate_to_action_mapping() const noexcept { return m_predicate_to_actions; }

const ApplicableActionProgram::SchemaPrograms& ApplicableActionProgram::schema_programs() const noexcept { return m_schema_programs; }

const ApplicableActionProgram::SchemaProgram& ApplicableActionProgram::applicability_program() const noexcept
{
    // Set by the constructor (create_action_datalog_program).
    return *m_applicability_program;  // NOLINT(bugprone-unchecked-optional-access)
}

const ConditionalEffectToPredicateMapping& ApplicableActionProgram::conditional_effect_to_predicate_mapping() const noexcept
{ return m_conditional_effect_to_predicate; }

datalog::Program<LiftedTag>& ApplicableActionProgram::datalog_program() noexcept { return m_datalog_program; }

const datalog::Program<LiftedTag>& ApplicableActionProgram::datalog_program() const noexcept { return m_datalog_program; }

const datalog::ConstProgramWorkspace<LiftedTag>& ApplicableActionProgram::const_program_workspace() const noexcept
{ return m_datalog_program.const_program_workspace(); }
}
