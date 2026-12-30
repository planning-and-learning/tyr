// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_PROGRAMS_RPG_HPP_
#define TYR_PLANNING_PROGRAMS_RPG_HPP_

#include "tyr/datalog/ground/program.hpp"
#include "tyr/datalog/lifted/program.hpp"
#include "tyr/datalog/translator/positive_normal_form.hpp"
#include "tyr/datalog/translator/renumber_variables.hpp"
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
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/declarations.hpp"

#include <concepts>
#include <memory>
#include <type_traits>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/maps/index_map.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{

/// The predicates of a durative action's run in a relaxed plan, each over its binding's objects: `running` holds for a
/// binding started (its start's snap-action derives it; an open action's is given), `ended` for one ended (its end's
/// snap-action derives it from `running`; an open action's is a goal, once per copy running: a plan ends what it starts).
/// The temporal RPG's snap-actions (Coles et al., POPF, ICAPS 2010; COLIN, JAIR 2012).
struct RunPredicates
{
    formalism::PredicateView<formalism::FluentTag> running;
    formalism::PredicateView<formalism::FluentTag> ended;
};

/// The actions each rule of a program comes from.
template<TaskKind Kind>
using RuleToActionMapping = urd::Map<urd::index<formalism::Rule<Kind>>, urd::Sequence<formalism::ActionVariantView<Kind>>>;

/// The actions each rule of a program comes from, as an instance of the rule leads to their bindings: a ground action's
/// row is fixed, a lifted action is grounded with the instance's binding.
template<TaskKind Kind>
using RuleToActionBindingMapping = std::conditional_t<std::same_as<Kind, GroundTag>,
                                                      urd::Map<urd::index<formalism::Rule<Kind>>, urd::Sequence<formalism::ActionRowView>, urd::dense>,
                                                      urd::Map<urd::index<formalism::Rule<Kind>>, urd::Sequence<formalism::ActionVariantView<LiftedTag>>>>;

/// Each durative action's run: the predicates of its started and of its ended bindings.
using RunPredicatesMapping = urd::Map<urd::index<formalism::ActionVariant<LiftedTag>>, RunPredicates>;

/// The atoms that stand for negated ones, none unless the program is in positive normal form.
struct RelaxedComplements
{
    using FluentRow = formalism::PredicateRowKey<formalism::FluentTag>;

    datalog::Complements<formalism::FluentTag> fluent_complements;
    datalog::Complements<formalism::DerivedTag> derived_complements;
    /// The rows of each fluent atom and of its complement, which holds in a state where the atom does not.
    urd::Sequence<std::pair<FluentRow, FluentRow>> fluent_rows;
};

/// The delete relaxation of a task. Any number of heuristics may share one: they only add rows to its repository.
template<TaskKind Kind>
class RPGProgram
{
public:
    using Action = std::conditional_t<std::same_as<Kind, GroundTag>, formalism::ActionVariantView<GroundTag>, formalism::ActionVariantView<LiftedTag>>;
    using Rule = urd::index<formalism::Rule<Kind>>;
    /// Rules are hash-consed, so actions with identical relaxed rules share one rule.
    using Actions = urd::Sequence<Action>;

    struct Parts
    {
        RuleToActionBindingMapping<Kind> rule_to_action;
        RuleToActionBindingMapping<Kind> rule_to_end;
        RunPredicatesMapping run_predicates;
        datalog::RuleSplitting rule_splitting;
        RelaxedComplements complements;
        datalog::Program<Kind> datalog_program;
    };

    /// With split_rules, action rules project away the variables that only some of their preconditions use (lifted tasks only).
    /// With positive_normal_form, the program keeps negated and derived conditions (ground tasks only).
    explicit RPGProgram(TaskPtr<Kind> task,
                        CostMode cost_mode = CostMode::UNIT,
                        bool split_rules = true,
                        bool positive_normal_form = default_positive_normal_form<Kind>);

    static RPGProgramPtr<Kind>
    create(TaskPtr<Kind> task, CostMode cost_mode = CostMode::UNIT, bool split_rules = true, bool positive_normal_form = default_positive_normal_form<Kind>)
    { return std::make_shared<RPGProgram>(std::move(task), cost_mode, split_rules, positive_normal_form); }

    [[nodiscard]] const TaskPtr<Kind>& task() const noexcept { return m_task; }

    /// The rules of an action's start (a durative action's) or of the action (an instantaneous one): its snap-action at
    /// its start, of cost 1.
    [[nodiscard]] const RuleToActionBindingMapping<Kind>& rule_to_action_mapping() const noexcept { return m_parts.rule_to_action; }

    /// The rules of a durative action's end: its snap-action at its end, of cost 1.
    [[nodiscard]] const RuleToActionBindingMapping<Kind>& rule_to_end_mapping() const noexcept { return m_parts.rule_to_end; }

    [[nodiscard]] const RunPredicatesMapping& run_predicates() const noexcept { return m_parts.run_predicates; }

    /// The splitting of the action rules, empty unless they were split.
    [[nodiscard]] const datalog::RuleSplitting& rule_splitting() const noexcept { return m_parts.rule_splitting; }

    /// Whether the program keeps negated and derived conditions.
    [[nodiscard]] bool is_positive_normal_form() const noexcept { return m_is_positive_normal_form; }

    [[nodiscard]] const RelaxedComplements& complements() const noexcept { return m_parts.complements; }

    datalog::Program<Kind>& datalog_program() noexcept { return m_parts.datalog_program; }

    [[nodiscard]] const datalog::Program<Kind>& datalog_program() const noexcept { return m_parts.datalog_program; }

    /// Not noexcept: the view accessors it goes through are checked and may throw.
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): value() is the check: it throws for a program without a goal
    [[nodiscard]] formalism::RuleBodyView<GroundTag> goal() const { return m_parts.datalog_program.program().goal().value(); }

private:
    TaskPtr<Kind> m_task;
    bool m_is_positive_normal_form;
    Parts m_parts;
};

template<>
RPGProgram<GroundTag>::RPGProgram(TaskPtr<GroundTag> task, CostMode cost_mode, bool split_rules, bool positive_normal_form);

template<>
RPGProgram<LiftedTag>::RPGProgram(TaskPtr<LiftedTag> task, CostMode cost_mode, bool split_rules, bool positive_normal_form);
}

#endif
