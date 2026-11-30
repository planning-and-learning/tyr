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
#include "tyr/planning/successors/monitor_program.hpp"
#include "tyr/planning/successors/symbolic_scope.hpp"
#include "tyr/planning/successors/duration_constraints.hpp"
#include "tyr/planning/successors/schedule_program.hpp"
#include "tyr/planning/successors/z3_solver.hpp"

#include <memory>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

template<TaskKind Kind, typename V>
class GoalStrategy
{
    static_assert(StateBuilderViewConcept<V, Kind>, "GoalStrategy: V is a view of a state of Kind (StateBuilderViewConcept).");

public:
    GoalStrategy() = default;
    virtual ~GoalStrategy() = default;

    /// Custom strategies opt into parallel search by returning an independently usable worker. Each returned worker is called serially, without OS-thread
    /// affinity. The target builder is borrowed, may not be registered yet, and may later be rejected as a duplicate or by pruning. Implementations must
    /// inspect its contents and must not retain it. Workers must give equivalent results for identical task, seed-state, and candidate-state contents. A
    /// strategy must not re-enter the search or wait for work from the same logical worker.
    [[nodiscard]] virtual GoalStrategyPtr<Kind, V> make_worker(urd::index<Worker>) const { return nullptr; }

    virtual bool is_static_goal_satisfied(const Task<Kind>& task) = 0;
    /// Of a state registered or being built (not registered yet).
    virtual bool is_dynamic_goal_satisfied(const V& seed_state, const V& state) = 0;

protected:
    GoalStrategy(const GoalStrategy&) = default;
    GoalStrategy& operator=(const GoalStrategy&) = default;
    GoalStrategy(GoalStrategy&&) = default;
    GoalStrategy& operator=(GoalStrategy&&) = default;
};

template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class ConjunctiveGoalStrategy : public GoalStrategy<Kind, V>
{
public:
    ConjunctiveGoalStrategy(const Task<Kind>& task) : m_goal(task.task().goal()) {}

    ConjunctiveGoalStrategy(formalism::ConjunctiveConditionView<GroundTag> goal) : m_goal(goal) {}

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal) { m_goal = goal; }

    static std::shared_ptr<ConjunctiveGoalStrategy<Kind, V>> create(const Task<Kind>& task) { return std::make_shared<ConjunctiveGoalStrategy<Kind, V>>(task); }

    static std::shared_ptr<ConjunctiveGoalStrategy<Kind, V>> create(formalism::ConjunctiveConditionView<GroundTag> goal)
    { return std::make_shared<ConjunctiveGoalStrategy<Kind, V>>(goal); }

    [[nodiscard]] GoalStrategyPtr<Kind, V> make_worker(urd::index<Worker>) const override { return create(m_goal); }

    bool is_static_goal_satisfied(const Task<Kind>& task) override { return is_statically_applicable(m_goal, task.static_state()); }

    bool is_dynamic_goal_satisfied(const V& seed_state, const V& state) override { return satisfies(seed_state, state); }

private:
    /// Whether the goal holds in `state`; where the state has values that depend on durations not fixed yet, whether some
    /// schedule meets the goal's constraints over them together with the state's (the solver, made on first need).
    [[nodiscard]] bool satisfies(const V& seed_state, const V& state) const
    {
        auto state_context = StateContext { *seed_state.context().task(), state };
        // Its hard formulas over the state trajectory hold where the plan ends here (PDDL 3).
        if (!m_monitors)
            m_monitors = state_context.task().monitors().make_worker();
        if (!monitors_accept(state_context, *m_monitors))
            return false;
        const auto& parts = urd::record(state_context.timeline());
        if (parts.values.empty())
            return is_dynamically_applicable(m_goal, state_context);
        m_scope.begin(parts, SymbolicMode::COMMIT);
        state_context.set_symbolic(&m_scope);
        if (!is_dynamically_applicable(m_goal, state_context))
            return false;
        m_parts = urd::clone(parts);
        m_scope.write_into(m_parts);
        if (!fold_symbolic_constraints(m_parts))
            return false;
        if (m_parts.constraints.empty())
            return true;
        if (!m_solver)
            m_solver = std::make_shared<Z3Solver>();
        m_program.assign(m_parts);
        return m_solver->satisfiable(m_program);
    }

    formalism::ConjunctiveConditionView<GroundTag> m_goal;
    /// The task's monitor program for this worker, made when it first checks a goal.
    mutable std::unique_ptr<MonitorProgram> m_monitors;
    mutable SymbolicScope m_scope;
    mutable TimelineBuilder m_parts;
    mutable std::shared_ptr<Z3Solver> m_solver;
    mutable ScheduleProgram m_program;
};

template<TaskKind Kind, typename V = StateBuilderView<Kind>>
class SerializedGoalStrategy : public GoalStrategy<Kind, V>
{
public:
    SerializedGoalStrategy(const Task<Kind>& task) : m_goal(task.task().goal()) {}

    SerializedGoalStrategy(formalism::ConjunctiveConditionView<GroundTag> goal) : m_goal(goal) {}

    static std::shared_ptr<SerializedGoalStrategy<Kind, V>> create(const Task<Kind>& task) { return std::make_shared<SerializedGoalStrategy<Kind, V>>(task); }

    static std::shared_ptr<SerializedGoalStrategy<Kind, V>> create(formalism::ConjunctiveConditionView<GroundTag> goal)
    { return std::make_shared<SerializedGoalStrategy<Kind, V>>(goal); }

    [[nodiscard]] GoalStrategyPtr<Kind, V> make_worker(urd::index<Worker>) const override { return create(m_goal); }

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
