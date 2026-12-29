// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HEURISTICS_GOAL_COUNT_HPP_
#define TYR_PLANNING_HEURISTICS_GOAL_COUNT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"

#include <memory>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
class GoalCountHeuristic : public Heuristic<Kind>
{
public:
    explicit GoalCountHeuristic(std::shared_ptr<const Task<Kind>> task);

    static std::shared_ptr<GoalCountHeuristic<Kind>> create(std::shared_ptr<const Task<Kind>> task);

    using Heuristic<Kind>::evaluate;

    [[nodiscard]] const Task<Kind>* task() const noexcept override;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) override;

    ygg::float_t evaluate(const ExtendedStateBuilderView<Kind>& state) override;

    [[nodiscard]] HeuristicPtr<Kind> make_worker() const override;

private:
    std::shared_ptr<const Task<Kind>> m_task;

    formalism::ConjunctiveConditionView<GroundTag> m_goal;
};

}

#endif
