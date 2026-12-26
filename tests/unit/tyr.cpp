// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include <gtest/gtest.h>
#include <tyr/tyr.hpp>

namespace tyr::tests
{

// The umbrella header alone is enough to parse and solve a task.
TEST(Tyr, SolvesATaskThroughTheUmbrellaHeader)
{
    const auto directory = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks/state-metric";
    auto parser = formalism::Parser(directory / "domain.pddl");
    const auto task = planning::Task<LiftedTag>::create(parser.parse_task(directory / "task.pddl"));
    auto environment = planning::Environment<DeterministicTag, LiftedTag>(task);

    const auto result = planning::brfs::find_solution(environment);

    EXPECT_EQ(result.status, planning::SearchStatus::SOLVED);
    ASSERT_TRUE(result.plan);
    EXPECT_EQ(result.plan.value().size(), 3);
}

}
