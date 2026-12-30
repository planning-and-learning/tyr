// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STRATEGIES_GOAL_HPP_
#define TYR_PLANNING_STRATEGIES_GOAL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"
#include "tyr/planning/successors/applicability.hpp"

#include <memory>
#include <ranges>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
class GoalStrategy
{
public:
    GoalStrategy() = default;
    virtual ~GoalStrategy() = default;

    /// A worker for parallel search: an independently usable one, or nullptr where the strategy runs sequentially only (a
    /// parallel search then fails). Each returned worker is called serially, without OS-thread
    /// affinity. The target builder is borrowed, may not be registered yet, and may later be rejected as a duplicate or by pruning. Implementations must
    /// inspect its contents and must not retain it. Workers must give equivalent results for identical task, seed-state, and candidate-state contents. A
    /// strategy must not re-enter the search or wait for work from the same logical worker.
    [[nodiscard]] virtual GoalStrategyPtr<Kind> make_worker(urd::index<Worker>) const = 0;

    virtual bool is_static_goal_satisfied(const Task<Kind>& task) = 0;
    /// Of a state registered or being built (not registered yet).
    virtual bool is_dynamic_goal_satisfied(const StateBuilderView<Kind>& seed_state, const StateBuilderView<Kind>& state) = 0;

protected:
    GoalStrategy(const GoalStrategy&) = default;
    GoalStrategy& operator=(const GoalStrategy&) = default;
    GoalStrategy(GoalStrategy&&) = default;
    GoalStrategy& operator=(GoalStrategy&&) = default;
};

/// Whether a state reaches the task's goal.
template<TaskKind Kind>
class ConjunctiveGoalStrategy : public GoalStrategy<Kind>
{
public:
    explicit ConjunctiveGoalStrategy(AxiomEvaluatorPtr<Kind> axioms) : m_axioms(std::move(axioms)), m_goal(m_axioms->task()->task().goal()) {}

    static std::shared_ptr<ConjunctiveGoalStrategy<Kind>> create(AxiomEvaluatorPtr<Kind> axioms)
    { return std::make_shared<ConjunctiveGoalStrategy<Kind>>(std::move(axioms)); }

    [[nodiscard]] GoalStrategyPtr<Kind> make_worker(urd::index<Worker>) const override { return create(m_axioms->make_worker()); }

    bool is_static_goal_satisfied(const Task<Kind>& task) override { return is_statically_applicable(m_goal, task.static_state()); }

    bool is_dynamic_goal_satisfied(const StateBuilderView<Kind>&, const StateBuilderView<Kind>& state) override
    { return reaches_goal(m_goal, StateContext { *m_axioms->task(), state }, *m_axioms); }

private:
    AxiomEvaluatorPtr<Kind> m_axioms;
    formalism::ConjunctiveConditionView<GroundTag> m_goal;
};

template<TaskKind Kind>
class SerializedGoalStrategy : public GoalStrategy<Kind>
{
public:
    explicit SerializedGoalStrategy(TaskPtr<Kind> task) : m_task(std::move(task)), m_goal(m_task->task().goal()) {}

    static std::shared_ptr<SerializedGoalStrategy<Kind>> create(TaskPtr<Kind> task) { return std::make_shared<SerializedGoalStrategy<Kind>>(std::move(task)); }

    [[nodiscard]] GoalStrategyPtr<Kind> make_worker(urd::index<Worker>) const override { return create(m_task); }

    bool is_static_goal_satisfied(const Task<Kind>& task) override { return is_statically_applicable(m_goal, task.static_state()); }

    bool is_dynamic_goal_satisfied(const StateBuilderView<Kind>& seed_state, const StateBuilderView<Kind>& state) override
    { return satisfies(seed_state, state); }

private:
    [[nodiscard]] bool satisfies(const StateBuilderView<Kind>& seed_state, const StateBuilderView<Kind>& state) const
    {
        const auto& task = *seed_state.context().task();
        // A plan ends every durative action it starts: a state with one open reaches no goal, as reaches_goal says.
        if (!std::ranges::empty(state.timeline().open()))
            return false;
        return count_satisfied_goals(task, state) > count_satisfied_goals(task, seed_state);
    }

    [[nodiscard]] ygg::uint_t count_satisfied_goals(const Task<Kind>& task, const StateBuilderView<Kind>& state) const
    {
        const auto state_context = StateContext { task, state };
        auto result = ygg::uint_t { 0 };

        for (auto literal : m_goal.literals(formalism::StaticTag {}))
            result += is_applicable(literal, state_context) ? 1 : 0;
        for (auto literal : m_goal.literals(formalism::DerivedTag {}))
            result += is_applicable(literal, state_context) ? 1 : 0;
        for (auto fact : m_goal.facts(formalism::PositiveTag {}))
            result += is_applicable<formalism::PositiveTag>(fact, state_context) ? 1 : 0;
        for (auto fact : m_goal.facts(formalism::NegativeTag {}))
            result += is_applicable<formalism::NegativeTag>(fact, state_context) ? 1 : 0;
        for (auto numeric_constraint : m_goal.numeric_constraints())
            result += is_applicable(numeric_constraint, state_context) ? 1 : 0;

        return result;
    }

    TaskPtr<Kind> m_task;
    formalism::ConjunctiveConditionView<GroundTag> m_goal;
};

template<TaskKind Kind>
class ExhaustiveGoalStrategy : public GoalStrategy<Kind>
{
public:
    static std::shared_ptr<ExhaustiveGoalStrategy<Kind>> create() { return std::make_shared<ExhaustiveGoalStrategy<Kind>>(); }

    [[nodiscard]] GoalStrategyPtr<Kind> make_worker(urd::index<Worker>) const override { return create(); }

    bool is_static_goal_satisfied(const Task<Kind>& task) override
    {
        static_cast<void>(task);
        return true;
    }

    bool is_dynamic_goal_satisfied(const StateBuilderView<Kind>&, const StateBuilderView<Kind>&) override { return false; }
};

}

#endif
