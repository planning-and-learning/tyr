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
#include "tyr/planning/programs/state_inputs.hpp"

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
        /// The schema's program, reading of a state what its rules read.
        explicit SchemaProgram(formalism::ProgramView<LiftedTag> program);

        formalism::ProgramView<LiftedTag> program;
        StateInputs inputs;
        formalism::analysis::RuleStrata<LiftedTag> strata;
        formalism::analysis::ListenerStrata listeners;
    };

    /// A program per action schema with its action rule and the rules of its conditional effects.
    using SchemaPrograms = urd::Store<urd::map<formalism::ActionVariantView<LiftedTag>, SchemaProgram>>;

    explicit ApplicableActionProgram(const formalism::PlanningTask<LiftedTag>& task);

    [[nodiscard]] const AppPredicateToActionMapping& predicate_to_action_mapping() const noexcept;
    [[nodiscard]] const SchemaPrograms& schema_programs() const noexcept;
    [[nodiscard]] const ConditionalEffectToPredicateMapping& conditional_effect_to_predicate_mapping() const noexcept;
    datalog::Program<LiftedTag>& datalog_program() noexcept;
    [[nodiscard]] const datalog::Program<LiftedTag>& datalog_program() const noexcept;
    [[nodiscard]] const datalog::ConstProgramWorkspace<LiftedTag>& const_program_workspace() const noexcept;

private:
    AppPredicateToActionMapping m_predicate_to_actions;
    SchemaPrograms m_schema_programs;
    ConditionalEffectToPredicateMapping m_conditional_effect_to_predicate;
    datalog::Program<LiftedTag> m_datalog_program;
};

}

#endif
