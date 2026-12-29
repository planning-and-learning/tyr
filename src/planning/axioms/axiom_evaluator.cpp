// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/axioms/axiom_evaluator.hpp"

#include "../program_statistics.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/ground/contexts/program.hpp"
#include "tyr/datalog/ground/workspaces/program.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/kckp/workspaces/program.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/datalog/solver.hpp"
#include "tyr/declarations.hpp"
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
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/extended_node_view.hpp"
#include "tyr/planning/programs/axiom.hpp"
#include "tyr/planning/require_same_task.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/ground/match_tree/match_tree.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"
#include "yggdrasil/formalism/row_view.hpp"

#include <algorithm>
#include <atomic>
#include <cassert>
#include <cista/containers/hash_storage.h>
#include <gtl/phmap.hpp>
#include <memory>
#include <optional>
#include <span>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/less.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/formatter.hpp>

/// AxiomEvaluator<Kind>, written once for both kinds.
namespace tyr::planning
{

template<TaskKind Kind>
struct AxiomEvaluator<Kind>::Impl
{
    /// What all workers share: the task, and the Datalog program of its axioms (none without axioms).
    struct Definition
    {
        explicit Definition(TaskPtr<Kind> task_) :
            task(std::move(task_)),
            program(task->task().has_axioms() ? std::make_unique<AxiomEvaluatorProgram<Kind>>(task->formalism_task()) : nullptr),
            num_task_derived_predicates(formalism::num_task_derived_predicates(task->task()))
        {
        }

        TaskPtr<Kind> task;
        std::unique_ptr<AxiomEvaluatorProgram<Kind>> program;
        /// The task's derived predicates: the program's first (read_derived_atoms_from_fact_set).
        std::size_t num_task_derived_predicates;
    };

    /// A worker's own: its workspace over the program, the builder through which derived atoms are
    /// interned into the task's repository, and the scratch of the derived rows read.
    struct Workspace
    {
        explicit Workspace(const Definition& definition) :
            workspace(definition.program ? std::make_unique<datalog::ProgramWorkspace<Kind>>(definition.program->datalog_program()) : nullptr)
        {
        }

        std::unique_ptr<datalog::ProgramWorkspace<Kind>> workspace;
        formalism::Builder builder;
        urd::Sequence<formalism::PredicateRowView<formalism::DerivedTag>> derived_bindings;
    };

    Impl(std::shared_ptr<const Definition> definition_) : definition(std::move(definition_)), evaluator(*definition) {}

    std::shared_ptr<const Definition> definition;
    Workspace evaluator;
};

template<TaskKind Kind>
AxiomEvaluator<Kind>::~AxiomEvaluator() = default;

template<TaskKind Kind>
AxiomEvaluatorPtr<Kind> AxiomEvaluator<Kind>::create(TaskPtr<Kind> task)
{ return AxiomEvaluatorPtr<Kind>(new AxiomEvaluator<Kind>(std::make_unique<Impl>(std::make_shared<const typename Impl::Definition>(std::move(task))))); }

template<TaskKind Kind>
AxiomEvaluator<Kind>::AxiomEvaluator(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

template<TaskKind Kind>
AxiomEvaluatorPtr<Kind> AxiomEvaluator<Kind>::make_worker() const
{ return AxiomEvaluatorPtr<Kind>(new AxiomEvaluator<Kind>(std::make_unique<Impl>(m_impl->definition))); }

template<TaskKind Kind>
const TaskPtr<Kind>& AxiomEvaluator<Kind>::task() const noexcept
{ return m_impl->definition->task; }

template<TaskKind Kind>
OwnedExtendedStateBuilderView<Kind> AxiomEvaluator<Kind>::extend(SharedUnextendedStateBuilderView<Kind> state)
{
    const auto& repository = state.context();
    require_same_task<Kind>("AxiomEvaluator::extend: the state is of a different task.", repository, *this);
    auto extended = ExtendedStateBuilder<Kind> { .unextended = std::move(state), .atom_storage = {} };
    auto& atoms = urd::builder_of(extended.atom_storage, repository.builders());

    if (auto& evaluator = m_impl->evaluator; evaluator.workspace)
    {
        const auto& definition = *m_impl->definition;
        auto& task_repository = *definition.task->repository();
        auto& workspace = *evaluator.workspace;
        workspace.reset_evaluation();
        insert_unextended_state(StateContext<Kind> { *definition.task, *extended.unextended }, task_repository, AllStateInputs {}, workspace);

        auto context = datalog::ProgramExecutionContext<Kind>::from_reset_workspace(workspace);
        datalog::compute_model(context);

        read_derived_atoms_from_fact_set(atoms,
                                         definition.num_task_derived_predicates,
                                         workspace,
                                         definition.program->row_to_atom(),
                                         task_repository,
                                         evaluator.builder,
                                         evaluator.derived_bindings);
    }
    return OwnedExtendedStateBuilderView<Kind>(std::move(extended), &repository);
}

template<TaskKind Kind>
OwnedExtendedNodeBuilderView<Kind> AxiomEvaluator<Kind>::extend(const UnextendedNodeBuilderView<Kind>& node)
{ return { ExtendedNodeBuilder<Kind> { .unextended = node.unpack(), .state = extend(node.state().unpack()) }, &node.context() }; }

template<TaskKind Kind>
std::optional<datalog::ProgramSummary> AxiomEvaluator<Kind>::statistics() const
{ return m_impl->evaluator.workspace ? summarize(*m_impl->evaluator.workspace) : std::nullopt; }

template<TaskKind Kind>
void AxiomEvaluator<Kind>::absorb_statistics(const AxiomEvaluator& worker)
{
    if (!worker.m_impl->evaluator.workspace)
        return;
    assert(m_impl->evaluator.workspace);
    ::tyr::planning::absorb_statistics(*m_impl->evaluator.workspace, *worker.m_impl->evaluator.workspace);
}

template class AxiomEvaluator<GroundTag>;
template class AxiomEvaluator<LiftedTag>;

}
