// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STRATEGIES_GOAL_HPP_
#define TYR_PLANNING_STRATEGIES_GOAL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/extended_state_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"

#include <concepts>
#include <memory>
#include <ranges>
#include <stdexcept>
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
    /// Of an extended state, whose state is registered or being built (not registered yet).
    virtual bool is_dynamic_goal_satisfied(const ExtendedStateBuilderView<Kind>& seed_state, const ExtendedStateBuilderView<Kind>& state) = 0;

    /// Whether the goal reads derived atoms, the same for every state: a search asks once. One that does not is tested by
    /// is_unextended_goal_satisfied, without evaluating the axioms.
    [[nodiscard]] virtual bool reads_derived_atoms() const { return true; }

    /// As is_dynamic_goal_satisfied, of states not extended: for a goal that does not read derived atoms only.
    virtual bool is_unextended_goal_satisfied([[maybe_unused]] const UnextendedStateBuilderView<Kind>& seed_state,
                                              [[maybe_unused]] const UnextendedStateBuilderView<Kind>& state)
    { throw std::logic_error("GoalStrategy: a strategy that does not read derived atoms must implement is_unextended_goal_satisfied."); }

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

    bool is_dynamic_goal_satisfied(const ExtendedStateBuilderView<Kind>&, const ExtendedStateBuilderView<Kind>& state) override
    { return reaches_goal(m_goal, ExtendedStateContext<Kind> { *m_axioms->task(), state }, *m_axioms); }

    [[nodiscard]] bool reads_derived_atoms() const override { return !std::ranges::empty(m_goal.literals(formalism::DerivedTag {})); }

    bool is_unextended_goal_satisfied(const UnextendedStateBuilderView<Kind>&, const UnextendedStateBuilderView<Kind>& state) override
    { return reaches_goal(m_goal, StateContext<Kind> { *m_axioms->task(), state }, *m_axioms); }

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

    bool is_dynamic_goal_satisfied(const ExtendedStateBuilderView<Kind>& seed_state, const ExtendedStateBuilderView<Kind>& state) override
    { return satisfies(ExtendedStateContext<Kind> { *m_task, seed_state }, ExtendedStateContext<Kind> { *m_task, state }); }

    [[nodiscard]] bool reads_derived_atoms() const override { return !std::ranges::empty(m_goal.literals(formalism::DerivedTag {})); }

    bool is_unextended_goal_satisfied(const UnextendedStateBuilderView<Kind>& seed_state, const UnextendedStateBuilderView<Kind>& state) override
    {
        return satisfies(StateContext<Kind> { *m_task, seed_state }, StateContext<Kind> { *m_task, state });
    }

private:
    template<StateEvaluationContext C>
    [[nodiscard]] bool satisfies(const C& seed_state, const C& state) const
    {
        // A plan ends every durative action it starts: a state with one open reaches no goal, as reaches_goal says.
        if (!std::ranges::empty(state.timeline().open()))
            return false;
        return count_satisfied_goals(state) > count_satisfied_goals(seed_state);
    }

    template<StateEvaluationContext C>
    [[nodiscard]] ygg::uint_t count_satisfied_goals(const C& state_context) const
    {
        auto result = ygg::uint_t { 0 };

        for (auto literal : m_goal.literals(formalism::StaticTag {}))
            result += is_applicable(literal, state_context) ? 1 : 0;
        if constexpr (std::same_as<C, ExtendedStateContext<Kind>>)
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

    bool is_dynamic_goal_satisfied(const ExtendedStateBuilderView<Kind>&, const ExtendedStateBuilderView<Kind>&) override { return false; }

    [[nodiscard]] bool reads_derived_atoms() const override { return false; }

    bool is_unextended_goal_satisfied(const UnextendedStateBuilderView<Kind>&, const UnextendedStateBuilderView<Kind>&) override { return false; }
};

}

#endif
