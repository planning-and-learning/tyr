// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_PROGRAMS_RPG_HPP_
#define TYR_PLANNING_PROGRAMS_RPG_HPP_

#include "tyr/datalog/ground/program.hpp"
#include "tyr/datalog/lifted/program.hpp"
#include "tyr/datalog/rule_splitting.hpp"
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

template<TaskKind Kind>
class RPGProgram
{
public:
    using Task = formalism::PlanningTask<Kind>;
    using Action = std::conditional_t<std::same_as<Kind, GroundTag>, formalism::ActionVariantView<GroundTag>, formalism::ActionVariantView<LiftedTag>>;
    using Rule = urd::index<formalism::Rule<Kind>>;
    /// Rules are hash-consed, so actions with identical relaxed rules share one rule.
    using Actions = urd::Store<urd::sequence<Action>>;
    using RuleToActionMapping = urd::Store<urd::map<Rule, Actions>>;

    /// With split_rules, action rules project away the variables that only some of their preconditions use (lifted tasks only).
    explicit RPGProgram(const Task& task, CostMode cost_mode = CostMode::UNIT, bool split_rules = false);

    [[nodiscard]] const RuleToActionMapping& rule_to_action_mapping() const noexcept { return m_rule_to_action; }

    /// The splitting of the action rules, empty unless they were split.
    [[nodiscard]] const datalog::RuleSplitting& rule_splitting() const noexcept { return m_rule_splitting; }

    datalog::Program<Kind>& datalog_program() noexcept { return m_datalog_program; }

    [[nodiscard]] const datalog::Program<Kind>& datalog_program() const noexcept { return m_datalog_program; }

    /// Not noexcept: the view accessors it goes through are checked and may throw.
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access): value() is the check: it throws for a program without a goal
    [[nodiscard]] formalism::RuleBodyView<GroundTag> goal() const { return m_datalog_program.program().goal().value(); }

private:
    RuleToActionMapping m_rule_to_action;
    datalog::RuleSplitting m_rule_splitting;
    datalog::Program<Kind> m_datalog_program;
};

template<>
RPGProgram<GroundTag>::RPGProgram(const formalism::PlanningTask<GroundTag>& task, CostMode cost_mode, bool split_rules);

template<>
RPGProgram<LiftedTag>::RPGProgram(const formalism::PlanningTask<LiftedTag>& task, CostMode cost_mode, bool split_rules);
}

#endif
