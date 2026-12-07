// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HEURISTICS_RPG_MAX_HPP_
#define TYR_PLANNING_HEURISTICS_RPG_MAX_HPP_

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
class MaxRPGHeuristic : public Heuristic<Kind, V>
{
public:
    /// Its relaxation reads no durative action, open action or timed initial literal: it takes no temporal task.
    static constexpr std::string_view algorithm_name = "MaxRPGHeuristic";
    static constexpr bool handles_temporal = false;

    /// With split_rules, the action rules project away variables that only some preconditions use (lifted tasks only).
    MaxRPGHeuristic(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode = CostMode::UNIT, bool split_rules = true);
    ~MaxRPGHeuristic() override;

    MaxRPGHeuristic(const MaxRPGHeuristic&) = delete;
    MaxRPGHeuristic& operator=(const MaxRPGHeuristic&) = delete;
    MaxRPGHeuristic(MaxRPGHeuristic&&) noexcept;
    MaxRPGHeuristic& operator=(MaxRPGHeuristic&&) noexcept;

    static MaxRPGHeuristicPtr<Kind, V>
    create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode = CostMode::UNIT, bool split_rules = true);

    using Heuristic<Kind, V>::evaluate;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override;
    ygg::float_t evaluate(const V& state) override;
    [[nodiscard]] HeuristicPtr<Kind, V> make_worker(ygg::ExecutionContextPtr execution_context) const override;
    void print_summary(size_t verbosity) const override;

private:
    struct Impl;
    explicit MaxRPGHeuristic(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

}

#endif
