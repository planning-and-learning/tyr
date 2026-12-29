// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "planning/parser.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/astar_eager.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/environments/deterministic/plans/plans.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/heuristics/blind.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/lifted/task_grounder_decl.hpp"

#include <cstddef>
#include <filesystem>
#include <fmt/format.h>
#include <gtest/gtest.h>
#include <set>
#include <stdexcept>
#include <string>
#include <urd/store.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::tests
{
namespace
{
using Texts = std::multiset<std::string>;

planning::TaskPtr<GroundTag> ground(const std::filesystem::path& domain, const std::filesystem::path& problem, bool disable_goal_relevance)
{
    const auto lifted = planning::Task<LiftedTag>::create(make_test_parser(domain).parse_task(problem));
    auto options = planning::GroundTaskInstantiationOptions {};
    options.disable_goal_relevance = disable_goal_relevance;
    auto task = lifted->instantiate_ground_task(options).task;
    if (!task)
        throw std::logic_error("grounding failed");
    return task;
}

/// The task of a problem of the goal-relevance domain.
planning::TaskPtr<GroundTag> ground(const std::string& problem, bool disable_goal_relevance = false)
{ return ground(task_fixture("goal-relevance/domain.pddl"), task_fixture("goal-relevance/" + problem + ".pddl"), disable_goal_relevance); }

std::string text(const auto& atom)
{
    auto result = std::string(atom.predicate().name()) + "(";
    for (const auto object : atom.objects())
        result += std::string(object.name());
    return result + ")";
}

/// The FDR variables of a task, each as its sorted atoms.
Texts variables(const planning::Task<GroundTag>& task)
{
    auto texts = Texts {};
    for (const auto variable : task.task().fluent_variables())
    {
        auto atoms = std::set<std::string> {};
        for (const auto atom : variable.atoms())
            atoms.insert(text(atom));
        auto joined = std::string {};
        for (const auto& atom : atoms)
            joined += (joined.empty() ? "" : " ") + atom;
        texts.insert(joined);
    }
    return texts;
}

Texts derived_atoms(const planning::Task<GroundTag>& task)
{
    auto texts = Texts {};
    for (const auto atom : task.task().derived_atoms())
        texts.insert(text(atom));
    return texts;
}

/// The metric of an optimal plan.
double optimal_metric(const planning::TaskPtr<GroundTag>& task)
{
    auto axiom_evaluator = planning::AxiomEvaluator<GroundTag>::create(task);
    auto repository = planning::StateRepository<GroundTag>::create(task);
    auto generator = planning::SuccessorGenerator<GroundTag>::create(task);
    auto heuristic = planning::BlindHeuristic<GroundTag>::create();
    const auto result = planning::astar_eager::find_solution(*deterministic_environment(generator, repository, axiom_evaluator), *heuristic, {});
    if (!result.plan)
        throw std::logic_error("no plan");
    const auto& successors = result.plan->successors();
    return successors.empty() ? result.plan->start_node().metric() : successors.back().node().metric();
}

/// The visits of cells that are no goal and the lamp are dropped, with the action that only switches it on; the dusty cells
/// stay, since a sweep costs one for each.
TEST(TyrPlanningGoalRelevanceTest, DropsWhatTheGoalDoesNotReach)
{
    const auto task = ground("one");

    EXPECT_EQ(variables(*task), (Texts { "at(c1) at(c2) at(c3)", "visited(c3)", "dusty(c1)", "dusty(c2)" }));
    EXPECT_EQ(derived_atoms(*task), (Texts { "explored(c3)" }));
    EXPECT_EQ(task->task().ground_axioms().size(), 1);
    EXPECT_EQ(task->task().ground_actions().size(), 7);  // 4 moves, 3 sweeps
    EXPECT_EQ(task->task().fluent_facts().size(), 3);
}

TEST(TyrPlanningGoalRelevanceTest, KeepsTheWholeTaskWhereDisabled)
{
    const auto task = ground("one", true);

    EXPECT_EQ(variables(*task), (Texts { "at(c1) at(c2) at(c3)", "visited(c1)", "visited(c2)", "visited(c3)", "dusty(c1)", "dusty(c2)", "lit()" }));
    EXPECT_EQ(derived_atoms(*task), (Texts { "explored(c1)", "explored(c2)", "explored(c3)" }));
    EXPECT_EQ(task->task().ground_actions().size(), 8);
}

/// States and conditions name variables and derived atoms by their position in the task.
TEST(TyrPlanningGoalRelevanceTest, NumbersWhatIsKeptFromZero)
{
    const auto task = ground("one");

    auto position = std::size_t { 0 };
    for (const auto variable : task->task().fluent_variables())
        EXPECT_EQ(variable.index().value, position++);
    position = 0;
    for (const auto atom : task->task().derived_atoms())
        EXPECT_EQ(atom.index().value, position++);
}

TEST(TyrPlanningGoalRelevanceTest, KeepsWhatTheGoalReaches)
{
    const auto task = ground("all");
    const auto whole = ground("all", true);

    EXPECT_EQ(variables(*task), variables(*whole));
    EXPECT_EQ(derived_atoms(*task), derived_atoms(*whole));
    EXPECT_EQ(task->task().ground_actions().size(), whole->task().ground_actions().size());
}

/// A goal that holds in every state reaches nothing.
TEST(TyrPlanningGoalRelevanceTest, StaticGoalLeavesNothing)
{
    const auto task = ground("none");

    EXPECT_TRUE(task->task().fluent_variables().empty());
    EXPECT_TRUE(task->task().ground_actions().empty());
    EXPECT_EQ(optimal_metric(task), 0);
}

TEST(TyrPlanningGoalRelevanceTest, KeepsTheCostOfOptimalPlans)
{
    for (const auto* problem : { "one", "all" })
        EXPECT_EQ(optimal_metric(ground(problem)), optimal_metric(ground(problem, true))) << problem;
    EXPECT_EQ(optimal_metric(ground("one")), 2);
}

/// Durative actions and a metric to maximize are not analyzed.
TEST(TyrPlanningGoalRelevanceTest, LeavesTasksItDoesNotCover)
{
    for (const auto* name : { "charge", "maximize" })
    {
        const auto domain = task_fixture(fmt::format("{}/domain.pddl", name));
        const auto problem = task_fixture(fmt::format("{}/{}-1.pddl", name, name));
        const auto task = ground(domain, problem, false);
        const auto whole = ground(domain, problem, true);
        EXPECT_EQ(variables(*task), variables(*whole)) << name;
        EXPECT_EQ(task->task().ground_actions().size(), whole->task().ground_actions().size()) << name;
    }
}

}
}
