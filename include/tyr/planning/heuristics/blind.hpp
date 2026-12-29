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

namespace tyr::planning
{

template<TaskKind Kind>
class BlindHeuristic : public Heuristic<Kind>
{
public:
    BlindHeuristic() = default;

    static std::shared_ptr<BlindHeuristic> create() { return std::make_shared<BlindHeuristic>(); }

    using Heuristic<Kind>::evaluate;

    void set_goal([[maybe_unused]] formalism::ConjunctiveConditionView<GroundTag> goal) override {}

    ygg::float_t evaluate([[maybe_unused]] const ExtendedStateBuilderView<Kind>& state) override { return ygg::float_t { 0 }; }

    [[nodiscard]] HeuristicPtr<Kind> make_worker() const override { return create(); }
};

}

#endif
