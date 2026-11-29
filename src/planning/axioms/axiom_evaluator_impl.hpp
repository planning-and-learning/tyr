// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_AXIOM_EVALUATOR_IMPL_HPP_
#define TYR_SRC_PLANNING_AXIOM_EVALUATOR_IMPL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"

#include <memory>
#include <utility>
#include <yggdrasil/execution/declarations.hpp>

/// The parts of AxiomEvaluator<Kind> that do not depend on the kind. Each kind's source file defines its
/// AxiomDefinition (shared by all workers), its AxiomWorkspace (one per worker) and extend.
namespace tyr::planning
{
namespace detail
{
template<TaskKind Kind>
struct AxiomDefinition;

template<TaskKind Kind>
struct AxiomWorkspace;
}

template<TaskKind Kind>
struct AxiomEvaluator<Kind>::Impl
{
    Impl(std::shared_ptr<const detail::AxiomDefinition<Kind>> definition_, ygg::ExecutionContextPtr execution_context) :
        definition(std::move(definition_)),
        evaluator(*definition, std::move(execution_context))
    {
    }

    std::shared_ptr<const detail::AxiomDefinition<Kind>> definition;
    detail::AxiomWorkspace<Kind> evaluator;
};

template<TaskKind Kind>
AxiomEvaluator<Kind>::~AxiomEvaluator() = default;

template<TaskKind Kind>
AxiomEvaluatorPtr<Kind> AxiomEvaluator<Kind>::create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context)
{
    return AxiomEvaluatorPtr<Kind>(
        new AxiomEvaluator<Kind>(std::make_unique<Impl>(std::make_shared<const detail::AxiomDefinition<Kind>>(std::move(task)), std::move(execution_context))));
}

template<TaskKind Kind>
AxiomEvaluator<Kind>::AxiomEvaluator(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

template<TaskKind Kind>
AxiomEvaluatorPtr<Kind> AxiomEvaluator<Kind>::make_worker(ygg::ExecutionContextPtr execution_context) const
{ return AxiomEvaluatorPtr<Kind>(new AxiomEvaluator<Kind>(std::make_unique<Impl>(m_impl->definition, std::move(execution_context)))); }

template<TaskKind Kind>
const TaskPtr<Kind>& AxiomEvaluator<Kind>::task() const noexcept
{ return m_impl->definition->task; }

template<TaskKind Kind>
const ygg::ExecutionContextPtr& AxiomEvaluator<Kind>::execution_context() const noexcept
{ return m_impl->evaluator.execution_context; }

}

#endif
