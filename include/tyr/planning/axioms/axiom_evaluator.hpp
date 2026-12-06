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
#include <urd/elements/pack.hpp>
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

    void extend(StateBuilder<Kind>& state_builder, const StateRepository<Kind>& repository);
    /// The axiom step for a successor of any environment: closes each of its states under the axioms in place, read
    /// through `repository` (its states'), unless it has its index already (the lookup found it registered: it holds its
    /// derived atoms); where nature acts, each outcome's metric then.
    template<GeneratedSuccessor<Kind> S>
    void extend(S& successor, const StateRepository<Kind>& repository);

    [[nodiscard]] AxiomEvaluatorPtr<Kind> make_worker(ygg::ExecutionContextPtr execution_context) const;

    [[nodiscard]] const TaskPtr<Kind>& task() const noexcept;
    [[nodiscard]] const ygg::ExecutionContextPtr& execution_context() const noexcept;

    /// The statistics of the Datalog program the axioms are evaluated by (a lifted one's; a ground one keeps none).
    void print_summary(size_t verbosity) const;
    /// Adds the statistics of `worker`, made by make_worker of this evaluator, to the ones print_summary prints.
    void absorb_statistics(const AxiomEvaluator& worker);

private:
    std::unique_ptr<Impl> m_impl;
};

extern template class AxiomEvaluator<GroundTag>;
extern template class AxiomEvaluator<LiftedTag>;

}

#endif
