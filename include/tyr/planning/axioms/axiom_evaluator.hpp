// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_AXIOMS_AXIOM_EVALUATOR_HPP_
#define TYR_PLANNING_AXIOMS_AXIOM_EVALUATOR_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_builder.hpp"

#include <concepts>
#include <cstddef>
#include <memory>
#include <urd/elements/builder.hpp>
#include <yggdrasil/execution/declarations.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
class AxiomEvaluator
{
private:
    struct Impl;

    explicit AxiomEvaluator(std::unique_ptr<Impl> impl);

public:
    /// An evaluator of `task`'s axioms, shared (an environment and a search keep it alive).
    [[nodiscard]] static AxiomEvaluatorPtr<Kind> create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context);
    ~AxiomEvaluator();

    AxiomEvaluator(const AxiomEvaluator&) = delete;
    AxiomEvaluator& operator=(const AxiomEvaluator&) = delete;
    AxiomEvaluator(AxiomEvaluator&&) = delete;
    AxiomEvaluator& operator=(AxiomEvaluator&&) = delete;

    void extend(urd::builder<State<Kind>, StateRepository<Kind>>& state_builder, const StateRepository<Kind>& repository);
    /// The axiom step for a successor of any environment: closes each of its states under the axioms in place, read
    /// through the state repository it carries, unless it has its index already (the lookup found it registered: it holds
    /// its derived atoms).
    template<GeneratedSuccessor<Kind> S>
    void extend(S& successor);

    [[nodiscard]] AxiomEvaluatorPtr<Kind> make_worker(ygg::ExecutionContextPtr execution_context) const;

    [[nodiscard]] const TaskPtr<Kind>& task() const noexcept;
    [[nodiscard]] const ygg::ExecutionContextPtr& execution_context() const noexcept;

    /// Lifted axioms are evaluated by a Datalog program, whose statistics this prints.
    void print_summary(size_t verbosity) const
        requires std::same_as<Kind, LiftedTag>;

private:
    std::unique_ptr<Impl> m_impl;
};

// Each kind defines extend in its own source file (src/planning/{ground,lifted}/axiom_evaluator.cpp).
template<>
void AxiomEvaluator<GroundTag>::extend(urd::builder<State<GroundTag>, StateRepository<GroundTag>>& state_builder, const StateRepository<GroundTag>& repository);
template<>
void AxiomEvaluator<LiftedTag>::extend(urd::builder<State<LiftedTag>, StateRepository<LiftedTag>>& state_builder, const StateRepository<LiftedTag>& repository);

extern template class AxiomEvaluator<GroundTag>;
extern template class AxiomEvaluator<LiftedTag>;

}

#endif
