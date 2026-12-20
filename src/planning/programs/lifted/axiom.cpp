// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/axiom.hpp"

#include "../common.hpp"
#include "../layered_program.hpp"
#include "tyr/formalism/atom_data.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_data.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_data.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_data.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_data.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_data.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_data.hpp"
#include "tyr/formalism/function_term_data.hpp"
#include "tyr/formalism/function_term_value_data.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/literal_data.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_data.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_data.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_data.hpp"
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
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_data.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_data.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_data.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <yggdrasil/formalism/row_data.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{
/// The rule of an axiom: its body the axiom's body over the axiom's variables (the task's literals), its head the axiom's.
auto create_axiom_rule(formalism::AxiomView<LiftedTag> axiom, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(context.builder());
    rule->cost = constant_cost<LiftedTag>(0, context);
    auto& conj_cond = urd::builder_of(rule->body, context.builder());

    const auto body = axiom.body();
    for (const auto variable : axiom.variables())
        urd::append(conj_cond.variables, variable);
    for (const auto literal : body.literals<formalism::StaticTag>())
        urd::append(urd::builder_of(conj_cond.static_literals, context.builder()).elements, urd::record(literal));
    for (const auto literal : body.literals<formalism::FluentTag>())
        urd::append(urd::builder_of(conj_cond.fluent_literals, context.builder()).elements, urd::record(literal));
    for (const auto literal : body.literals<formalism::DerivedTag>())
        urd::append(urd::builder_of(conj_cond.derived_literals, context.builder()).elements, urd::record(literal));
    for (const auto numeric_constraint : body.numeric_constraints())
        urd::append(urd::builder_of(conj_cond.numeric_constraints, context.builder()).elements, numeric_constraint);

    urd::append(rule->derived_heads, axiom.head());

    return context.destination().insert(*rule, context.builder());
}

auto create_axiom_program(formalism::TaskView<LiftedTag> task, formalism::Repository& repository)
{
    auto builder = formalism::Builder();
    auto context = formalism::GroundingContext(builder, repository);
    auto program = formalism::checkout<formalism::Program<LiftedTag>>(builder);

    translate_task_symbols(task, *program);

    for (const auto axiom : task.domain().axioms())
        urd::append(program->rules, create_axiom_rule(axiom, context).first);
    for (const auto axiom : task.axioms())
        urd::append(program->rules, create_axiom_rule(axiom, context).first);

    return repository.insert(*program, builder).first;
}

auto create_axiom_datalog_program(const formalism::PlanningTask<LiftedTag>& planning_task)
{
    const auto task = planning_task.task();
    auto repository = layer_over(planning_task.repository());
    const auto program = create_axiom_program(task, *repository);

    auto rules = datalog::RuleMapping {};
    auto result = transform(LayeredProgram { program, std::move(repository) }, rules, decompose_static_literals_pass());
    return datalog::Program<LiftedTag>(result.program, std::move(result.repository));
}
}

template<>
AxiomEvaluatorProgram<LiftedTag>::AxiomEvaluatorProgram(const formalism::PlanningTask<LiftedTag>& task) : m_datalog_program(create_axiom_datalog_program(task))
{
}
}
