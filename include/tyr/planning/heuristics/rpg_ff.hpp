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
#include <memory>
#include <string_view>
#include <urd/kinds.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/execution/declarations.hpp>

namespace tyr::planning
{

template<TaskKind Kind, typename V>
class FFRPGHeuristic : public Heuristic<Kind, V>
{
public:
    /// Its relaxation reads no durative action, open action or timed initial literal: it takes no temporal task.
    static constexpr std::string_view algorithm_name = "FFRPGHeuristic";
    static constexpr bool handles_temporal = false;

    /// With split_rules, the action rules project away variables that only some preconditions use (lifted tasks only).
    FFRPGHeuristic(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode = CostMode::UNIT, bool split_rules = true);
    ~FFRPGHeuristic() override;

    FFRPGHeuristic(const FFRPGHeuristic&) = delete;
    FFRPGHeuristic& operator=(const FFRPGHeuristic&) = delete;
    FFRPGHeuristic(FFRPGHeuristic&&) noexcept;
    FFRPGHeuristic& operator=(FFRPGHeuristic&&) noexcept;

    static FFRPGHeuristicPtr<Kind, V>
    create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode = CostMode::UNIT, bool split_rules = true);

    using Heuristic<Kind, V>::evaluate;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override;
    ygg::float_t evaluate(const V& state) override;
    [[nodiscard]] HeuristicPtr<Kind, V> make_worker(ygg::ExecutionContextPtr execution_context) const override;
    [[nodiscard]] const urd::Store<urd::set<formalism::ActionRowView>>* relaxed_plan() const override;
    void print_summary(size_t verbosity) const override;
    void absorb_statistics(const Heuristic<Kind, V>& worker) override;

private:
    struct Impl;
    explicit FFRPGHeuristic(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

}

#endif
