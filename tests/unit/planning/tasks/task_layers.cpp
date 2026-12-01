// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "planning/parser.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <utility>
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::tests
{

/// Two planning Tasks of one formalism task: each grounds and registers into its own layers, over the frozen task's
/// repository and FDR context, which neither changes.
TEST(TyrPlanningTaskTest, TasksOfOneFormalismTaskWriteIntoTheirOwnLayers)
{
    const auto root = std::filesystem::path(BENCHMARKS_DIR);
    const auto formalism_task =
        make_test_parser(root / "classical/tests/philosophers/domain.pddl").parse_task(root / "classical/tests/philosophers/test-1.pddl");
    const auto frozen_variables = formalism_task.fdr_context()->variables().size();

    auto first = tyr::planning::Task<LiftedTag>::create(formalism_task);
    auto second = tyr::planning::Task<LiftedTag>::create(formalism_task);
    EXPECT_EQ(first->repository()->parent(), formalism_task.repository().get());
    EXPECT_EQ(second->repository()->parent(), formalism_task.repository().get());
    EXPECT_NE(first->repository(), second->repository());
    EXPECT_EQ(first->fdr_context()->variables().size(), frozen_variables);

    // The frozen task's facts, found through a layer.
    for (const auto atom : formalism_task.task().atoms<formalism::FluentTag>())
        EXPECT_EQ(std::as_const(*first->fdr_context()).fact(atom), formalism_task.fdr_context()->fact(atom));

    auto context = ygg::ExecutionContext::create(1);
    auto axiom_evaluator = tyr::planning::AxiomEvaluator<LiftedTag>::create(first, context);
    auto monitors = tyr::planning::MonitorProgram<LiftedTag>::create(first, context);
    auto state_repository = tyr::planning::StateRepository<LiftedTag>::create(first);
    auto successor_generator = tyr::planning::SuccessorGenerator<LiftedTag>::create(first, context);
    const auto initial = tyr::tests::owned_initial_node(*state_repository, *axiom_evaluator);
    ASSERT_FALSE(tyr::tests::get_labeled_successor_nodes(*successor_generator, initial, {}, *state_repository, *axiom_evaluator, *monitors).empty());

    EXPECT_GT(first->fdr_context()->variables().size(), frozen_variables);
    EXPECT_EQ(second->fdr_context()->variables().size(), frozen_variables);
    EXPECT_EQ(formalism_task.fdr_context()->variables().size(), frozen_variables);
}

}
