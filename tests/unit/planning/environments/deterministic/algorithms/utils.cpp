// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include <gtest/gtest.h>
#include <stdexcept>
#include <string_view>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager.hpp>
#include <tyr/planning/environments/deterministic/algorithms/brfs.hpp>
#include <tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/utils.hpp>
#include <tyr/planning/heuristics/blind.hpp>

namespace tyr::tests
{
namespace
{
template<typename Callable>
void expect_invalid_argument_message(Callable callable, std::string_view expected_message)
{
    try
    {
        callable();
        FAIL() << "Expected std::invalid_argument.";
    }
    catch (const std::invalid_argument& exception)
    {
        EXPECT_NE(std::string_view(exception.what()).find(expected_message), std::string_view::npos) << exception.what();
    }
}
}

TEST(PlanningAlgorithmUtilsTest, ComputeSuccessorGValueUsesUnitActionCosts)
{ EXPECT_EQ(tyr::planning::compute_successor_g_value(3.0, 9.0, CostMode::UNIT), 4.0); }

TEST(PlanningAlgorithmUtilsTest, ComputeSuccessorGValueUsesGeneratedMetricWithGeneralActionCosts)
{ EXPECT_EQ(tyr::planning::compute_successor_g_value(3.0, 9.0, CostMode::GENERAL), 9.0); }

TEST(PlanningAlgorithmUtilsTest, ComputeSuccessorGValueRejectsUnknownCostMode)
{ EXPECT_THROW((void) tyr::planning::compute_successor_g_value(3.0, 9.0, static_cast<CostMode>(255)), std::runtime_error); }

TEST(PlanningAlgorithmUtilsTest, BlindHeuristicHasNoRelaxedPlan)
{
    auto heuristic = tyr::planning::BlindHeuristic<GroundTag> {};

    EXPECT_EQ(heuristic.relaxed_plan(), nullptr);
}

TEST(PlanningAlgorithmUtilsTest, DefaultConstructedBasicSolverAdaptersRejectMissingRequiredMembers)
{
    auto astar_solver = tyr::planning::astar_eager::Solver<GroundTag> {};
    auto brfs_solver = tyr::planning::brfs::Solver<GroundTag> {};
    auto gbfs_solver = tyr::planning::gbfs_lazy::Solver<GroundTag> {};
    auto iw_solver = tyr::planning::iw::Solver<GroundTag> {};
    auto siw_solver = tyr::planning::siw::Solver<GroundTag> {};

    expect_invalid_argument_message([&]() { (void) astar_solver.solve(); }, "astar_eager::Solver::solve(): environment is required");
    expect_invalid_argument_message([&]() { (void) brfs_solver.solve(); }, "brfs::Solver::solve(): environment is required");
    expect_invalid_argument_message([&]() { (void) gbfs_solver.solve(); }, "gbfs_lazy::Solver::solve(): environment is required");
    expect_invalid_argument_message([&]() { (void) iw_solver.solve(); }, "iw::find_solution(...): BRFS environment is required");
    expect_invalid_argument_message([&]() { (void) siw_solver.solve(); }, "siw::find_solution(...): IW BRFS environment is required");
}

TEST(PlanningAlgorithmUtilsTest, DefaultConstructedWidthSolverAdaptersExposeNestedDefaults)
{
    auto iw_solver = tyr::planning::iw::Solver<GroundTag> {};

    EXPECT_EQ(iw_solver.brfs_solver.environment, nullptr);
    EXPECT_EQ(iw_solver.max_arity, tyr::planning::iw::MaxArity);
    EXPECT_EQ(iw_solver.options.event_handler, nullptr);

    auto siw_solver = tyr::planning::siw::Solver<GroundTag> {};

    EXPECT_EQ(siw_solver.iw_solver.brfs_solver.environment, nullptr);
    EXPECT_EQ(siw_solver.iw_solver.max_arity, tyr::planning::iw::MaxArity);
    EXPECT_EQ(siw_solver.iw_solver.options.event_handler, nullptr);
    EXPECT_EQ(siw_solver.options.event_handler, nullptr);
}

}
