// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "heuristic.hpp"
#include "tyr/planning/heuristics/lmcut.hpp"
#include "tyr/planning/heuristics/rpg_add.hpp"
#include "tyr/planning/heuristics/rpg_ff.hpp"
#include "tyr/planning/heuristics/rpg_max.hpp"

#include <stdexcept>
#include <string>

namespace tyr::tests
{
namespace
{
/// The heuristics' values of a problem's initial state.
struct Values
{
    ygg::float_t max;
    ygg::float_t add;
    ygg::float_t ff;
    ygg::float_t lmcut;

    friend bool operator==(const Values&, const Values&) = default;

    friend void PrintTo(const Values& values, std::ostream* out)
    { *out << "max=" << values.max << " add=" << values.add << " ff=" << values.ff << " lmcut=" << values.lmcut; }
};

template<TaskKind Kind>
HeuristicContext<Kind> create_context(const std::string& problem, const std::string& domain = "positive_normal_form")
{
    const auto fixture = ygg::common::root_path() / "tests/support/data/planning/heuristics" / domain;
    return create_heuristic_context<Kind>(fixture / "domain.pddl", fixture / (problem + ".pddl"));
}

Values evaluate(const std::string& problem, bool positive_normal_form, const std::string& domain = "positive_normal_form")
{
    auto context = create_context<GroundTag>(problem, domain);
    const auto node = owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto state = built_state(node);
    const auto cost_mode = CostMode::UNIT;
    return { planning::MaxRPGHeuristic<GroundTag>::create(context.task, cost_mode, true, positive_normal_form)->evaluate(state),
             planning::AddRPGHeuristic<GroundTag>::create(context.task, cost_mode, true, positive_normal_form)->evaluate(state),
             planning::FFRPGHeuristic<GroundTag>::create(context.task, cost_mode, true, positive_normal_form)->evaluate(state),
             planning::LMCutHeuristic<GroundTag>::create(context.task, cost_mode, positive_normal_form)->evaluate(state) };
}
}

/// Entering a locked door takes unlocking it first.
TEST(TyrPlanningPositiveNormalFormTest, NegatedFluentConditionCounts)
{
    EXPECT_EQ(evaluate("negated_fluent", false), (Values { 1, 1, 1, 1 }));
    EXPECT_EQ(evaluate("negated_fluent", true), (Values { 2, 2, 2, 2 }));
}

/// Leaving takes that no door is locked: both are unlocked first, which only hmax counts as one.
TEST(TyrPlanningPositiveNormalFormTest, NegatedDerivedConditionCounts)
{
    EXPECT_EQ(evaluate("negated_derived", false), (Values { 1, 1, 1, 1 }));
    EXPECT_EQ(evaluate("negated_derived", true), (Values { 2, 3, 3, 3 }));
}

TEST(TyrPlanningPositiveNormalFormTest, NegatedDerivedGoalCounts)
{
    EXPECT_EQ(evaluate("derived_goal", false), (Values { 0, 0, 0, 0 }));
    EXPECT_EQ(evaluate("derived_goal", true), (Values { 1, 1, 1, 1 }));
}

/// A condition on the recursion of its own axiom counts as failing: an underestimate, but no false dead end.
TEST(TyrPlanningPositiveNormalFormTest, RecursiveAxiomsUnderestimate) { EXPECT_EQ(evaluate("recursive_axioms", true), (Values { 0, 0, 0, 0 })); }

/// The condition of an action that only deletes is true after another such action: no false dead end.
TEST(TyrPlanningPositiveNormalFormTest, ActionsThatOnlyDeleteCount)
{
    EXPECT_EQ(evaluate("negated_fluent", true, "only_deletes"), (Values { 2, 2, 2, 2 }));
    EXPECT_EQ(evaluate("negated_derived", true, "only_deletes"), (Values { 2, 2, 2, 2 }));
}

TEST(TyrPlanningPositiveNormalFormTest, LiftedTaskThrows)
{
    const auto context = create_context<LiftedTag>("negated_fluent");
    EXPECT_THROW(planning::FFRPGHeuristic<LiftedTag>::create(context.task, CostMode::UNIT, true, true), std::invalid_argument);
}
}
