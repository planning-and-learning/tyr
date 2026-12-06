/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_PLANNING_AXIOM_EVALUATOR_HPP_
#define TYR_PLANNING_AXIOM_EVALUATOR_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/state_builder.hpp"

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
    AxiomEvaluator(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context);
    ~AxiomEvaluator();

    AxiomEvaluator(const AxiomEvaluator&) = delete;
    AxiomEvaluator& operator=(const AxiomEvaluator&) = delete;
    AxiomEvaluator(AxiomEvaluator&&) = delete;
    AxiomEvaluator& operator=(AxiomEvaluator&&) = delete;

    void compute_extended_state(urd::builder<State<Kind>, StateRepository<Kind>>& state_builder, const StateRepository<Kind>& repository);
    [[nodiscard]] AxiomEvaluatorPtr<Kind> make_worker(ygg::ExecutionContextPtr execution_context) const;

    [[nodiscard]] const TaskPtr<Kind>& get_task() const noexcept;
    [[nodiscard]] const ygg::ExecutionContextPtr& get_execution_context() const noexcept;

    /// Lifted axioms are evaluated by a Datalog program, whose statistics this prints.
    void print_summary(size_t verbosity) const
        requires std::same_as<Kind, LiftedTag>;

    /// Adds the statistics of `worker`, made by make_worker of this evaluator, to the ones print_summary prints.
    void absorb_statistics(const AxiomEvaluator& worker)
        requires std::same_as<Kind, LiftedTag>;

private:
    std::unique_ptr<Impl> m_impl;
};

// Each kind defines compute_extended_state in its own source file (src/planning/{ground,lifted}/axiom_evaluator.cpp).
template<>
void AxiomEvaluator<GroundTag>::compute_extended_state(urd::builder<State<GroundTag>, StateRepository<GroundTag>>& state_builder,
                                                       const StateRepository<GroundTag>& repository);
template<>
void AxiomEvaluator<LiftedTag>::compute_extended_state(urd::builder<State<LiftedTag>, StateRepository<LiftedTag>>& state_builder,
                                                       const StateRepository<LiftedTag>& repository);

extern template class AxiomEvaluator<GroundTag>;
extern template class AxiomEvaluator<LiftedTag>;

}

#endif
