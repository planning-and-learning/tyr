// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_PROGRAMS_LIFTED_ACTION_HPP_
#define TYR_PLANNING_PROGRAMS_LIFTED_ACTION_HPP_

#include "tyr/datalog/lifted/program.hpp"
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
#include "tyr/planning/programs/mapping.hpp"
#include "tyr/planning/programs/state_inputs.hpp"

#include <optional>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{

class ApplicableActionProgram
{
public:
    struct SchemaProgram
    {
        /// A program evaluated over a state that holds what the rules of `reads` read (its own and those of the effects its
        /// actions query).
        SchemaProgram(formalism::ProgramView<LiftedTag> program, formalism::ProgramView<LiftedTag> reads);

        formalism::ProgramView<LiftedTag> program;
        StateInputs inputs;
        formalism::analysis::RuleStrata<LiftedTag> strata;
        formalism::analysis::ListenerStrata listeners;
    };

    /// A program per action schema with its action rule, over a state that holds what its effect rules read too.
    using SchemaPrograms = urd::Store<urd::map<formalism::ActionVariantView<LiftedTag>, SchemaProgram>>;

    explicit ApplicableActionProgram(const formalism::PlanningTask<LiftedTag>& task);

    /// Its actions, in the order of their rules, each with its applicability predicate and its conditional effects'
    /// predicates, nested as its choices nest.
    [[nodiscard]] const MappingActions& actions() const noexcept;
    [[nodiscard]] const AppPredicateToActionMapping& predicate_to_action_mapping() const noexcept;
    [[nodiscard]] const SchemaPrograms& schema_programs() const noexcept;
    /// The program of all action rules, which a state is evaluated with.
    [[nodiscard]] const SchemaProgram& applicability_program() const noexcept;
    [[nodiscard]] const ConditionalEffectToPredicateMapping& conditional_effect_to_predicate_mapping() const noexcept;
    datalog::Program<LiftedTag>& datalog_program() noexcept;
    [[nodiscard]] const datalog::Program<LiftedTag>& datalog_program() const noexcept;
    [[nodiscard]] const datalog::ConstProgramWorkspace<LiftedTag>& const_program_workspace() const noexcept;

private:
    MappingActions m_actions;
    AppPredicateToActionMapping m_predicate_to_actions;
    SchemaPrograms m_schema_programs;
    std::optional<SchemaProgram> m_applicability_program;
    ConditionalEffectToPredicateMapping m_conditional_effect_to_predicate;
    datalog::Program<LiftedTag> m_datalog_program;
};

}

#endif
