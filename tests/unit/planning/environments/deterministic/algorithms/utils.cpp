// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/parser.hpp"

#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <tyr/planning/environments/deterministic/algorithms/astar_eager.hpp>
#include <tyr/planning/environments/deterministic/algorithms/brfs.hpp>
#include <tyr/planning/environments/deterministic/algorithms/gbfs_lazy.hpp>
#include <tyr/planning/environments/deterministic/algorithms/iw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/siw.hpp>
#include <tyr/planning/environments/deterministic/algorithms/utils.hpp>
#include <tyr/planning/axioms/axiom_evaluator.hpp>
#include <tyr/planning/heuristics/blind.hpp>
#include <tyr/planning/successors/successor_generator.hpp>
#include <tyr/planning/tasks/ground/task.hpp>
#include <tyr/planning/tasks/lifted/task.hpp>
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::tests
{
namespace
{
/// The deterministic environment of a ground gripper task (what a solver is made over).
std::shared_ptr<tyr::planning::Environment<tyr::DeterministicTag, GroundTag>> gripper_environment()
{
    const auto root = std::filesystem::path(BENCHMARKS_DIR);
    auto execution_context = ygg::ExecutionContext::create(1);
    auto task = tyr::planning::Task<LiftedTag>(make_test_parser(root / "classical/tests/gripper/domain.pddl").parse_task(root / "classical/tests/gripper/test-1.pddl"))
                    .instantiate_ground_task(*execution_context)
                    .task;
    return std::make_shared<tyr::planning::Environment<tyr::DeterministicTag, GroundTag>>(tyr::planning::SuccessorGenerator<GroundTag>::create(task, execution_context),
                                                                                         tyr::planning::StateRepository<GroundTag>::create(task),
                                                                                         tyr::planning::AxiomEvaluator<GroundTag>::create(task, execution_context));
}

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

TEST(PlanningAlgorithmUtilsTest, SolverAdaptersRejectMissingRequiredMembersWhenMade)
{
    expect_invalid_argument_message([] { (void) tyr::planning::astar_eager::Solver<GroundTag>(nullptr, nullptr); }, "astar_eager::Solver: environment is required");
    expect_invalid_argument_message([] { (void) tyr::planning::brfs::Solver<GroundTag>(nullptr); }, "brfs::Solver: environment is required");
    expect_invalid_argument_message([] { (void) tyr::planning::gbfs_lazy::Solver<GroundTag>(nullptr, nullptr); }, "gbfs_lazy::Solver: environment is required");

    const auto environment = gripper_environment();
    expect_invalid_argument_message([&] { (void) tyr::planning::astar_eager::Solver<GroundTag>(environment, nullptr); }, "astar_eager::Solver: heuristic is required");
    expect_invalid_argument_message([&] { (void) tyr::planning::gbfs_lazy::Solver<GroundTag>(environment, nullptr); }, "gbfs_lazy::Solver: heuristic is required");
}

TEST(PlanningAlgorithmUtilsTest, WidthSolverAdaptersExposeNestedDefaults)
{
    const auto environment = gripper_environment();
    auto iw_solver = tyr::planning::iw::Solver<GroundTag>(tyr::planning::brfs::Solver<GroundTag>(environment));

    EXPECT_EQ(iw_solver.brfs_solver().environment(), environment);
    EXPECT_EQ(iw_solver.max_arity, tyr::planning::iw::MaxArity);
    EXPECT_EQ(iw_solver.options.event_handler, nullptr);

    auto siw_solver = tyr::planning::siw::Solver<GroundTag>(iw_solver);

    EXPECT_EQ(siw_solver.iw_solver().brfs_solver().environment(), environment);
    EXPECT_EQ(siw_solver.iw_solver().max_arity, tyr::planning::iw::MaxArity);
    EXPECT_EQ(siw_solver.iw_solver().options.event_handler, nullptr);
    EXPECT_EQ(siw_solver.options.event_handler, nullptr);
}

}
