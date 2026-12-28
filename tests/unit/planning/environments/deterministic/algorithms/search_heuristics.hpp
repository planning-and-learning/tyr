// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_HEURISTICS_HPP_
#define TYR_TESTS_UNIT_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_HEURISTICS_HPP_

#include "search_statistics.hpp"

#include <stdexcept>
#include <string>
#include <tyr/declarations.hpp>
#include <tyr/planning/heuristics/blind.hpp>
#include <tyr/planning/heuristics/landmark_count.hpp>
#include <tyr/planning/heuristics/lmcut.hpp>
#include <tyr/planning/heuristics/rpg_add.hpp>
#include <tyr/planning/heuristics/rpg_ff.hpp>
#include <tyr/planning/heuristics/rpg_max.hpp>
#include <utility>

namespace tyr::tests
{

inline std::pair<std::string, CostMode> parse_costed_heuristic_key(const std::string& key)
{
    const auto pos = key.rfind('_');
    if (pos == std::string::npos)
        throw std::invalid_argument("parse_costed_heuristic_key(...): missing cost suffix in key: " + key);

    const auto suffix = key.substr(pos + 1);
    if (suffix == "unit")
        return { key.substr(0, pos), CostMode::UNIT };
    if (suffix == "general")
        return { key.substr(0, pos), CostMode::GENERAL };

    throw std::invalid_argument("parse_costed_heuristic_key(...): unknown cost suffix in key: " + key);
}

template<TaskKind Kind>
planning::HeuristicPtr<Kind> create_search_heuristic(const std::string& name, const SearchContext<Kind>& context, CostMode cost_mode)
{
    if (name == "blind")
        return planning::BlindHeuristic<Kind>::create();
    if (name == "hmax")
        return planning::MaxRPGHeuristic<Kind>::create(context.task, cost_mode);
    if (name == "hadd")
        return planning::AddRPGHeuristic<Kind>::create(context.task, cost_mode);
    if (name == "hff")
        return planning::FFRPGHeuristic<Kind>::create(context.task, cost_mode);
    if (name == "hlmcut")
        return planning::LMCutHeuristic<Kind>::create(context.task, cost_mode);
    if (name == "hlmcount")
        return planning::LandmarkCountHeuristic<Kind>::create(context.task);
    throw std::invalid_argument("create_search_heuristic(...): unknown heuristic: " + name);
}

}

#endif
