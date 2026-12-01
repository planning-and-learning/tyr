// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "../axiom_evaluator_impl.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/datalog/solver.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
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
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/programs/axiom.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/schedule_program.hpp"
#include "tyr/planning/successors/schedule_program.hpp"
#include "tyr/planning/successors/z3_solver.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"
#include "yggdrasil/formalism/row_view.hpp"

#include <algorithm>
#include <atomic>
#include <cista/containers/hash_storage.h>
#include <fmt/ostream.h>
#include <gtl/phmap.hpp>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/less.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/execution/onetbb.hpp>
#include <yggdrasil/formatting/formatter.hpp>

namespace tyr::planning
{
namespace detail
{
template<>
struct AxiomDefinition<LiftedTag>
{
    explicit AxiomDefinition(TaskPtr<LiftedTag> task_) : task(std::move(task_)), program()
    {
        if (task->task().has_axioms())
            program = std::make_unique<AxiomEvaluatorProgram<LiftedTag>>(task->formalism_task());
    }

    TaskPtr<LiftedTag> task;
    std::unique_ptr<AxiomEvaluatorProgram<LiftedTag>> program;
};

template<>
struct AxiomWorkspace<LiftedTag>
{
    AxiomWorkspace(const AxiomDefinition<LiftedTag>& definition, ygg::ExecutionContextPtr execution_context_) :
        execution_context(std::move(execution_context_)),
        workspace(definition.program ? std::make_unique<datalog::ProgramWorkspace<LiftedTag>>(definition.program->datalog_program()) : nullptr),
        derived_bindings()
    {
    }

    ygg::ExecutionContextPtr execution_context;
    std::unique_ptr<datalog::ProgramWorkspace<LiftedTag>> workspace;
    urd::Store<urd::sequence<formalism::PredicateRowView<formalism::DerivedTag>>> derived_bindings;
    /// The solver of the schedules of states with values that depend on durations not fixed yet (symbolic_witness), and
    /// the program it decides.
    Z3Solver solver;
    ScheduleProgram program;
};
}

template<>
void AxiomEvaluator<LiftedTag>::extend(urd::builder<State<LiftedTag>, StateRepository<LiftedTag>>& state_builder, const StateRepository<LiftedTag>& repository)
{
    auto& evaluator = m_impl->evaluator;
    if (!evaluator.workspace)
        return;

    auto& workspace = *evaluator.workspace;
    workspace.reset_evaluation();

    // A value that depends on a duration not fixed yet is its value at a schedule of the state: its axiom conditions
    // over such values the successor generator decided (their sides its constraints), each the same at every schedule.
    const auto& parts = state_builder.timeline;
    auto witness = std::optional<urd::Store<urd::sequence<ygg::float_t>>> {};
    if (!parts.values.empty())
        witness = symbolic_witness(parts, evaluator.solver, evaluator.program);
    insert_unextended_state(StateContext<LiftedTag> { repository, state_builder },
                            *m_impl->definition->task->repository(),
                            AllStateInputs {},
                            workspace,
                            witness.has_value() ? std::span<const ygg::float_t>(*witness) : std::span<const ygg::float_t> {});

    auto ctx = datalog::ProgramExecutionContext<LiftedTag>::from_reset_workspace(workspace);
    datalog::execute_model(ctx, *evaluator.execution_context);

    read_derived_atoms_from_fact_set(state_builder,
                                     *m_impl->definition->task->repository(),
                                     num_task_derived_predicates(m_impl->definition->task->formalism_task().task()),
                                     workspace,
                                     evaluator.derived_bindings);
}

template<TaskKind Kind>
void AxiomEvaluator<Kind>::print_summary(size_t verbosity) const
    requires std::same_as<Kind, LiftedTag>
{
    if (verbosity < 1 || !m_impl->evaluator.workspace)
        return;

    const auto& workspace = *m_impl->evaluator.workspace;
    std::cout << "[Axiom evaluator] Summary" << '\n';
    fmt::print(std::cout, "{}\n", workspace.statistics);
    datalog::print_rule_statistics(workspace.engine.rules);
}

template class AxiomEvaluator<LiftedTag>;

}
