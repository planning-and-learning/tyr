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

#ifndef TYR_PLANNING_HEURISTICS_RPG_FF_HPP_
#define TYR_PLANNING_HEURISTICS_RPG_FF_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/heuristic.hpp"

#include <cstddef>
#include <memory>
#include <urd/kinds.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/execution/declarations.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
class FFRPGHeuristic : public Heuristic<Kind>
{
public:
    /// With split_rules, the action rules project away variables that only some preconditions use (lifted tasks only).
    FFRPGHeuristic(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode = CostMode::UNIT, SplitOptions split_rules = true);
    ~FFRPGHeuristic() override;

    FFRPGHeuristic(const FFRPGHeuristic&) = delete;
    FFRPGHeuristic& operator=(const FFRPGHeuristic&) = delete;
    FFRPGHeuristic(FFRPGHeuristic&&) noexcept;
    FFRPGHeuristic& operator=(FFRPGHeuristic&&) noexcept;

    static FFRPGHeuristicPtr<Kind>
    create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode = CostMode::UNIT, SplitOptions split_rules = true);

    using Heuristic<Kind>::evaluate;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override;
    ygg::float_t evaluate(const StateView<Kind>& state) override;
    [[nodiscard]] HeuristicPtr<Kind> make_worker(ygg::ExecutionContextPtr execution_context) const override;
    [[nodiscard]] const urd::Store<urd::set<formalism::ActionRowView>>* get_relaxed_plan() const override;
    void print_summary(size_t verbosity) const override;
    void absorb_statistics(const Heuristic<Kind>& worker) override;

private:
    struct Impl;
    explicit FFRPGHeuristic(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

}

#endif
