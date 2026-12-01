// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STRATEGIES_GOAL_HPP_
#define TYR_PLANNING_STRATEGIES_GOAL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/monitors/monitor_program.hpp"
#include "tyr/planning/successors/symbolic_scope.hpp"
#include "tyr/planning/successors/schedule_program.hpp"
#include "tyr/planning/successors/z3_solver.hpp"

#include <memory>
#include <utility>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::planning
{

template<TaskKind Kind, typename V>
class GoalStrategy
{
    static_assert(StateBuilderViewConcept<V, Kind>, "GoalStrategy: V is a view of a state of Kind (StateBuilderViewConcept).");

public:
    GoalStrategy() = default;
    virtual ~GoalStrategy() = default;

    /// A worker for parallel search: an independently usable one, or nullptr where the strategy runs sequentially only (a
    /// parallel search then fails). Each returned worker is called serially, without OS-thread
    /// affinity. The target builder is borrowed, may not be registered yet, and may later be rejected as a duplicate or by pruning. Implementations must
    /// inspect its contents and must not retain it. Workers must give equivalent results for identical task, seed-state, and candidate-state contents. A
    /// strategy must not re-enter the search or wait for work from the same logical worker.
    [[nodiscard]] virtual GoalStrategyPtr<Kind, V> make_worker(urd::index<Worker>) const = 0;

    virtual bool is_static_goal_satisfied(const Task<Kind>& task) = 0;
    /// Of a state registered or being built (not registered yet).
    virtual bool is_dynamic_goal_satisfied(const V& seed_state, const V& state) = 0;

protected:
    GoalStrategy(const GoalStrategy&) = default;
    GoalStrategy& operator=(const GoalStrategy&) = default;
    GoalStrategy(GoalStrategy&&) = default;
    GoalStrategy& operator=(GoalStrategy&&) = default;
};

/// Whether a state reaches the task's goal (and its hard formulas over the state trajectory hold, and some schedule meets
/// its constraints over durations). Not thread-safe: a check works in the instance's own monitor program, scope and
/// solver, so each worker has its own (make_worker), called serially.
template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class ConjunctiveGoalStrategy : public GoalStrategy<Kind, V>
{
public:
    /// The goal of `task`, its hard formulas over the state trajectory checked with `monitors` (the task's program, used by
    /// this worker only).
    ConjunctiveGoalStrategy(TaskPtr<Kind> task, MonitorProgramPtr<Kind> monitors) :
        m_task(std::move(task)),
        m_goal(m_task->task().goal()),
        m_monitors(std::move(monitors)),
        m_scope(),
        m_parts(),
        m_solver(),
        m_program()
    {
    }

    static std::shared_ptr<ConjunctiveGoalStrategy<Kind, V>> create(TaskPtr<Kind> task, MonitorProgramPtr<Kind> monitors)
    { return std::make_shared<ConjunctiveGoalStrategy<Kind, V>>(std::move(task), std::move(monitors)); }

    /// A worker with its own worker of the monitor program (on its own execution context).
    [[nodiscard]] GoalStrategyPtr<Kind, V> make_worker(urd::index<Worker>) const override
    { return create(m_task, m_monitors->make_worker(ygg::ExecutionContext::create(1))); }

    bool is_static_goal_satisfied(const Task<Kind>& task) override { return is_statically_applicable(m_goal, task.static_state()); }

    bool is_dynamic_goal_satisfied(const V& seed_state, const V& state) override { return satisfies(seed_state, state); }

private:
    /// Whether the goal holds in `state`; where the state has values that depend on durations not fixed yet, whether some
    /// schedule meets the goal's constraints over them together with the state's.
    [[nodiscard]] bool satisfies(const V& seed_state, const V& state)
    {
        auto state_context = StateContext { *seed_state.context().task(), state };
        // Its hard formulas over the state trajectory hold where the plan ends here (PDDL 3).
        if (!monitors_accept(state_context, *m_monitors))
            return false;
        const auto& parts = urd::record(state_context.timeline());
        if (parts.values.empty())
            return is_dynamically_applicable(m_goal, state_context);
        m_scope.begin(parts);
        if (!is_dynamically_applicable(m_goal, state_context.with_symbolic(m_scope, Commit {})))
            return false;
        m_parts = parts;
        m_scope.write_into(m_parts);
        if (!m_parts.fold_constraints())
            return false;
        if (m_parts.constraints.empty())
            return true;
        m_program.assign(m_parts);
        return m_solver.satisfiable(m_program);
    }

    TaskPtr<Kind> m_task;
    formalism::ConjunctiveConditionView<GroundTag> m_goal;
    MonitorProgramPtr<Kind> m_monitors;
    SymbolicScope m_scope;
    TimelineBuilder m_parts;
    Z3Solver m_solver;
    ScheduleProgram m_program;
};

template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class SerializedGoalStrategy : public GoalStrategy<Kind, V>
{
public:
    explicit SerializedGoalStrategy(TaskPtr<Kind> task) : m_task(std::move(task)), m_goal(m_task->task().goal()) {}

    static std::shared_ptr<SerializedGoalStrategy<Kind, V>> create(TaskPtr<Kind> task) { return std::make_shared<SerializedGoalStrategy<Kind, V>>(std::move(task)); }

    [[nodiscard]] GoalStrategyPtr<Kind, V> make_worker(urd::index<Worker>) const override { return create(m_task); }

    bool is_static_goal_satisfied(const Task<Kind>& task) override { return is_statically_applicable(m_goal, task.static_state()); }

    bool is_dynamic_goal_satisfied(const V& seed_state, const V& state) override { return satisfies(seed_state, state); }

private:
    [[nodiscard]] bool satisfies(const V& seed_state, const V& state) const
    {
        const auto& task = *seed_state.context().task();
        return count_satisfied_goals(task, state) > count_satisfied_goals(task, seed_state);
    }

    [[nodiscard]] ygg::uint_t count_satisfied_goals(const Task<Kind>& task, const V& state) const
    {
        const auto state_context = StateContext { task, state };
        auto result = ygg::uint_t { 0 };

        for (auto literal : m_goal.template literals<formalism::StaticTag>())
            result += is_applicable(literal, state_context) ? 1 : 0;
        for (auto literal : m_goal.template literals<formalism::DerivedTag>())
            result += is_applicable(literal, state_context) ? 1 : 0;
        for (auto fact : m_goal.template facts<formalism::PositiveTag>())
            result += is_applicable<formalism::PositiveTag>(fact, state_context) ? 1 : 0;
        for (auto fact : m_goal.template facts<formalism::NegativeTag>())
            result += is_applicable<formalism::NegativeTag>(fact, state_context) ? 1 : 0;
        for (auto numeric_constraint : m_goal.numeric_constraints())
            result += is_applicable(numeric_constraint, state_context) ? 1 : 0;

        return result;
    }

    TaskPtr<Kind> m_task;
    formalism::ConjunctiveConditionView<GroundTag> m_goal;
};

template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class ExhaustiveGoalStrategy : public GoalStrategy<Kind, V>
{
public:
    static std::shared_ptr<ExhaustiveGoalStrategy<Kind, V>> create() { return std::make_shared<ExhaustiveGoalStrategy<Kind, V>>(); }

    [[nodiscard]] GoalStrategyPtr<Kind, V> make_worker(urd::index<Worker>) const override { return create(); }

    bool is_static_goal_satisfied(const Task<Kind>& task) override
    {
        static_cast<void>(task);
        return true;
    }

    bool is_dynamic_goal_satisfied(const V&, const V&) override { return false; }
};

}

#endif
