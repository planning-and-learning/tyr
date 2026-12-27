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
#include <optional>
#include <type_traits>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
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

/// Each durative action's run: the predicates of its started and of its ended bindings.
using RunPredicatesMapping = urd::Map<urd::index<formalism::ActionVariant<LiftedTag>>, RunPredicates>;

/// The atoms that stand for negated ones in a program in positive normal form.
struct RelaxedNegation
{
    using FluentRow = formalism::PredicateRowKey<formalism::FluentTag>;

    datalog::Complements<formalism::FluentTag> fluent_complements;
    datalog::Complements<formalism::DerivedTag> derived_complements;
    /// The rows of each fluent atom and of its complement, which holds in a state where the atom does not.
    urd::Sequence<std::pair<FluentRow, FluentRow>> fluent_rows;
};

template<TaskKind Kind>
class RPGProgram
{
public:
    using Task = formalism::PlanningTask<Kind>;
    using Action = std::conditional_t<std::same_as<Kind, GroundTag>, formalism::ActionVariantView<GroundTag>, formalism::ActionVariantView<LiftedTag>>;
    using Rule = urd::index<formalism::Rule<Kind>>;
    /// Rules are hash-consed, so actions with identical relaxed rules share one rule.
    using Actions = urd::Sequence<Action>;

    struct Parts
    {
        RuleToActionMapping<Kind> rule_to_action;
        RuleToActionMapping<Kind> rule_to_end;
        RunPredicatesMapping run_predicates;
        datalog::RuleSplitting rule_splitting;
        std::optional<RelaxedNegation> negation;
        datalog::Program<Kind> datalog_program;
    };

    /// With split_rules, action rules project away the variables that only some of their preconditions use (lifted tasks only).
    /// With positive_normal_form, the program keeps negated and derived conditions (ground tasks only).
    explicit RPGProgram(const Task& task, CostMode cost_mode = CostMode::UNIT, bool split_rules = false, bool positive_normal_form = false);

    /// The rules of an action's start (a durative action's) or of the action (an instantaneous one): its snap-action at
    /// its start, of cost 1.
    [[nodiscard]] const RuleToActionMapping<Kind>& rule_to_action_mapping() const noexcept { return m_parts.rule_to_action; }

    /// The rules of a durative action's end: its snap-action at its end, of cost 1.
    [[nodiscard]] const RuleToActionMapping<Kind>& rule_to_end_mapping() const noexcept { return m_parts.rule_to_end; }

    [[nodiscard]] const RunPredicatesMapping& run_predicates() const noexcept { return m_parts.run_predicates; }

    /// The splitting of the action rules, empty unless they were split.
    [[nodiscard]] const datalog::RuleSplitting& rule_splitting() const noexcept { return m_parts.rule_splitting; }

    /// The atoms that stand for negated ones, none unless the program is in positive normal form.
    [[nodiscard]] const std::optional<RelaxedNegation>& negation() const noexcept { return m_parts.negation; }

    datalog::Program<Kind>& datalog_program() noexcept { return m_parts.datalog_program; }

    [[nodiscard]] const datalog::Program<Kind>& datalog_program() const noexcept { return m_parts.datalog_program; }

    /// Not noexcept: the view accessors it goes through are checked and may throw.
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): value() is the check: it throws for a program without a goal
    [[nodiscard]] formalism::RuleBodyView<GroundTag> goal() const { return m_parts.datalog_program.program().goal().value(); }

private:
    Parts m_parts;
};

/// The row of `predicate` (a RunPredicates') that the binding `action` of a durative action names (its objects),
/// interned in `repository` through `builder`.
inline formalism::PredicateRowKey<formalism::FluentTag> binding_row(formalism::PredicateView<formalism::FluentTag> predicate,
                                                                    formalism::ActionRowView action,
                                                                    formalism::Builder& builder,
                                                                    formalism::Repository& repository)
{
    auto row = formalism::checkout<ygg::Row<formalism::Predicate<formalism::FluentTag>>>(builder);
    row->relation = predicate;
    for (const auto value : action.values())
        row->values.push_back(value);
    return repository.insert(*row, builder).first.index();
}

template<>
RPGProgram<GroundTag>::RPGProgram(const formalism::PlanningTask<GroundTag>& task, CostMode cost_mode, bool split_rules, bool positive_normal_form);

template<>
RPGProgram<LiftedTag>::RPGProgram(const formalism::PlanningTask<LiftedTag>& task, CostMode cost_mode, bool split_rules, bool positive_normal_form);
}

#endif
