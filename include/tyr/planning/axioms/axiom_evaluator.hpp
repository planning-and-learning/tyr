// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_AXIOMS_AXIOM_EVALUATOR_HPP_
#define TYR_PLANNING_AXIOMS_AXIOM_EVALUATOR_HPP_

#include "tyr/datalog/statistics/program.hpp"
#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_builder.hpp"

#include <concepts>
#include <cstddef>
#include <fmt/base.h>
#include <memory>
#include <optional>
#include <urd/elements/pack.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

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
    [[nodiscard]] static AxiomEvaluatorPtr<Kind> create(TaskPtr<Kind> task);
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

    [[nodiscard]] AxiomEvaluatorPtr<Kind> make_worker() const;

    [[nodiscard]] const TaskPtr<Kind>& task() const noexcept;

    /// The statistics of the Datalog program the axioms are evaluated by (a lifted one's; a ground one keeps none).
    [[nodiscard]] std::optional<datalog::ProgramSummary> statistics() const;
    /// Adds the statistics of `worker`, made by make_worker of this evaluator, to its statistics.
    void absorb_statistics(const AxiomEvaluator& worker);

private:
    std::unique_ptr<Impl> m_impl;
};

extern template class AxiomEvaluator<GroundTag>;
extern template class AxiomEvaluator<LiftedTag>;

}

/// The statistics of its Datalog program.
template<::tyr::TaskKind Kind>
struct fmt::formatter<tyr::planning::AxiomEvaluator<Kind>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::planning::AxiomEvaluator<Kind>& value, fmt::format_context& ctx) const;
};

#endif
