// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HEURISTICS_LMCUT_HPP_
#define TYR_PLANNING_HEURISTICS_LMCUT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"

#include <cstddef>
#include <fmt/base.h>
#include <memory>
#include <string_view>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
class LMCutHeuristic : public Heuristic<Kind>
{
public:
    /// Its relaxation reads no durative action, open action or timed initial literal: it takes no temporal task.
    static constexpr std::string_view algorithm_name = "LMCutHeuristic";
    static constexpr bool handles_temporal = false;

    /// With positive_normal_form, the relaxation keeps negated and derived conditions (ground tasks only).
    LMCutHeuristic(TaskPtr<Kind> task, CostMode cost_mode = CostMode::UNIT, bool positive_normal_form = default_positive_normal_form<Kind>);
    /// Evaluates `program`, one without split rules, which it may share with other heuristics.
    explicit LMCutHeuristic(RPGProgramPtr<Kind> program);
    ~LMCutHeuristic() override;

    LMCutHeuristic(const LMCutHeuristic&) = delete;
    LMCutHeuristic& operator=(const LMCutHeuristic&) = delete;
    LMCutHeuristic(LMCutHeuristic&&) noexcept;
    LMCutHeuristic& operator=(LMCutHeuristic&&) noexcept;

    static LMCutHeuristicPtr<Kind>
    create(TaskPtr<Kind> task, CostMode cost_mode = CostMode::UNIT, bool positive_normal_form = default_positive_normal_form<Kind>);
    static LMCutHeuristicPtr<Kind> create(RPGProgramPtr<Kind> program);

    using Heuristic<Kind>::evaluate;

    [[nodiscard]] const Task<Kind>* task() const noexcept override;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override;
    ygg::float_t evaluate(const StateBuilderView<Kind>& state) override;
    [[nodiscard]] HeuristicPtr<Kind> make_worker() const override;
    fmt::format_context::iterator format_statistics(fmt::format_context& ctx) const override;

private:
    struct Impl;
    explicit LMCutHeuristic(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

}

#endif
