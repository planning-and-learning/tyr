// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HEURISTICS_RPG_FF_HPP_
#define TYR_PLANNING_HEURISTICS_RPG_FF_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"

#include <cstddef>
#include <fmt/base.h>
#include <memory>
#include <urd/kinds.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
class FFRPGHeuristic : public Heuristic<Kind>
{
public:
    /// With split_rules, the action rules project away variables that only some preconditions use (lifted tasks only).
    /// With positive_normal_form, the relaxation keeps negated and derived conditions (ground tasks only).
    FFRPGHeuristic(TaskPtr<Kind> task,
                   CostMode cost_mode = CostMode::UNIT,
                   bool split_rules = true,
                   bool positive_normal_form = default_positive_normal_form<Kind>);
    /// Evaluates `program`, which it may share with other heuristics.
    explicit FFRPGHeuristic(RPGProgramPtr<Kind> program);
    ~FFRPGHeuristic() override;

    FFRPGHeuristic(const FFRPGHeuristic&) = delete;
    FFRPGHeuristic& operator=(const FFRPGHeuristic&) = delete;
    FFRPGHeuristic(FFRPGHeuristic&&) noexcept;
    FFRPGHeuristic& operator=(FFRPGHeuristic&&) noexcept;

    static FFRPGHeuristicPtr<Kind>
    create(TaskPtr<Kind> task, CostMode cost_mode = CostMode::UNIT, bool split_rules = true, bool positive_normal_form = default_positive_normal_form<Kind>);
    static FFRPGHeuristicPtr<Kind> create(RPGProgramPtr<Kind> program);

    using Heuristic<Kind>::evaluate;

    [[nodiscard]] const Task<Kind>* task() const noexcept override;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override;
    ygg::float_t evaluate(const StateBuilderView<Kind>& state) override;
    [[nodiscard]] HeuristicPtr<Kind> make_worker() const override;
    [[nodiscard]] const urd::Set<formalism::ActionRowView>* relaxed_plan() const override;
    fmt::format_context::iterator format_statistics(fmt::format_context& ctx) const override;
    void absorb_statistics(const Heuristic<Kind>& worker) override;

private:
    struct Impl;
    explicit FFRPGHeuristic(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

}

#endif
