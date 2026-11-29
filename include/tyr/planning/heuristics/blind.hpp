// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_HEURISTICS_BLIND_HPP_
#define TYR_PLANNING_HEURISTICS_BLIND_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/heuristics/heuristic.hpp"

#include <memory>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/execution/declarations.hpp>

namespace tyr::planning
{

template<TaskKind Kind, typename V>
class BlindHeuristic : public Heuristic<Kind, V>
{
public:
    BlindHeuristic() = default;

    static std::shared_ptr<BlindHeuristic> create() { return std::make_shared<BlindHeuristic>(); }

    using Heuristic<Kind, V>::evaluate;

    void set_goal([[maybe_unused]] formalism::ConjunctiveConditionView<GroundTag> goal) override {}

    ygg::float_t evaluate([[maybe_unused]] const V& state) override { return ygg::float_t { 0 }; }

    [[nodiscard]] HeuristicPtr<Kind, V> make_worker([[maybe_unused]] ygg::ExecutionContextPtr execution_context) const override { return create(); }
};

}

#endif
