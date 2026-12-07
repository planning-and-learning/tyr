// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HEURISTICS_LMCUT_HPP_
#define TYR_PLANNING_HEURISTICS_LMCUT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"

#include <cstddef>
#include <memory>
#include <string_view>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/execution/declarations.hpp>

namespace tyr::planning
{

template<TaskKind Kind, typename V>
class LMCutHeuristic : public Heuristic<Kind, V>
{
public:
    /// Its relaxation reads no durative action, open action or timed initial literal: it takes no temporal task.
    static constexpr std::string_view algorithm_name = "LMCutHeuristic";
    static constexpr bool handles_temporal = false;

    LMCutHeuristic(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode = CostMode::UNIT);
    ~LMCutHeuristic() override;

    LMCutHeuristic(const LMCutHeuristic&) = delete;
    LMCutHeuristic& operator=(const LMCutHeuristic&) = delete;
    LMCutHeuristic(LMCutHeuristic&&) noexcept;
    LMCutHeuristic& operator=(LMCutHeuristic&&) noexcept;

    static LMCutHeuristicPtr<Kind, V> create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode = CostMode::UNIT);

    using Heuristic<Kind, V>::evaluate;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override;
    ygg::float_t evaluate(const V& state) override;
    formalism::AtomViewList<GroundTag, formalism::FluentTag> compute_cut_frontier_atoms(const V& state);
    [[nodiscard]] HeuristicPtr<Kind, V> make_worker(ygg::ExecutionContextPtr execution_context) const override;
    void print_summary(size_t verbosity) const override;

private:
    struct Impl;
    explicit LMCutHeuristic(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

}

#endif
