// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_TASK_FEATURES_HPP_
#define TYR_SRC_PLANNING_TASK_FEATURES_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/temporal_part_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/monitor_program.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace tyr::planning
{

/// Whether a lifted expression reads ?duration, or a fluent function `functions` marks (by index).
inline bool reads_durations(formalism::FunctionExpressionView<LiftedTag> expression, const std::vector<bool>& functions)
{
    return std::visit(
        [&]<typename E>(const E& part) -> bool
        {
            if constexpr (std::same_as<E, formalism::Duration>)
            {
                return true;
            }
            else if constexpr (std::same_as<E, formalism::FunctionTermView<LiftedTag, formalism::FluentTag>>)
            {
                const auto function = static_cast<std::size_t>(part.function().index().value);
                return function < functions.size() && functions[function];
            }
            else if constexpr (std::same_as<E, formalism::UnaryOperatorView<LiftedTag, formalism::ArithmeticOperatorKind>>)
            {
                return reads_durations(part.operand(), functions);
            }
            else if constexpr (std::same_as<E, formalism::BinaryOperatorView<LiftedTag, formalism::ArithmeticOperatorKind>>)
            {
                return reads_durations(part.left_operand(), functions) || reads_durations(part.right_operand(), functions);
            }
            else if constexpr (std::same_as<E, formalism::MultiOperatorView<LiftedTag, formalism::ArithmeticOperatorKind>>)
            {
                return std::ranges::any_of(part.operands(), [&](const auto operand) { return reads_durations(operand, functions); });
            }
            else
            {
                return false;
            }
        },
        expression);
}

/// Whether a ground expression (a metric's) reads a fluent function `functions` marks (by index), or total-cost where
/// `cost` (its increments may depend on durations).
inline bool reads_durations(formalism::FunctionExpressionView<GroundTag> expression, const std::vector<bool>& functions, bool cost)
{
    return std::visit(
        [&]<typename E>(const E& part) -> bool
        {
            if constexpr (std::same_as<E, formalism::FunctionTermView<GroundTag, formalism::FluentTag>>)
            {
                const auto function = static_cast<std::size_t>(part.function().index().value);
                return function < functions.size() && functions[function];
            }
            else if constexpr (std::same_as<E, formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag>>)
            {
                return cost;
            }
            else if constexpr (std::same_as<E, formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                return reads_durations(part.operand(), functions, cost);
            }
            else if constexpr (std::same_as<E, formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                return reads_durations(part.left_operand(), functions, cost) || reads_durations(part.right_operand(), functions, cost);
            }
            else if constexpr (std::same_as<E, formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                return std::ranges::any_of(part.operands(), [&](const auto operand) { return reads_durations(operand, functions, cost); });
            }
            else
            {
                return false;
            }
        },
        expression);
}

/// Whether a lifted condition's numeric constraints read ?duration or a function `functions` marks.
inline bool reads_durations(formalism::ConjunctiveConditionView<LiftedTag> condition, const std::vector<bool>& functions)
{
    return std::ranges::any_of(condition.numeric_constraints(),
                               [&](const auto constraint)
                               { return reads_durations(constraint.left_operand(), functions) || reads_durations(constraint.right_operand(), functions); });
}

/// The fluent functions (by index) whose values may depend on a duration not fixed yet: those a numeric effect gives a
/// value read from ?duration or from such a function.
inline std::vector<bool> durative_functions(formalism::DomainView domain)
{
    auto functions = std::vector<bool>();
    for (const auto function : domain.fluent_functions())
        functions.resize(std::max(functions.size(), static_cast<std::size_t>(function.index().value) + 1), false);
    auto changed = true;
    while (changed)
    {
        changed = false;
        for (const auto action : domain.actions())
            formalism::for_each_effect(action,
                                       [&](formalism::ConditionalEffectView<LiftedTag> effect, formalism::OutcomePath /*path*/)
                                       {
                                           for (const auto numeric_effect : effect.effect().numeric_effects())
                                           {
                                               const auto function = static_cast<std::size_t>(numeric_effect.fterm().function().index().value);
                                               if (function < functions.size() && !functions[function] && reads_durations(numeric_effect.fexpr(), functions))
                                               {
                                                   functions[function] = true;
                                                   changed = true;
                                               }
                                           }
                                       });
    }
    return functions;
}

/// Whether an action's total-cost increment may depend on a duration not fixed yet: it reads ?duration, or a function
/// `functions` marks.
inline bool reads_durations_in_costs(formalism::DomainView domain, const std::vector<bool>& functions)
{
    auto reads = false;
    for (const auto action : domain.actions())
        formalism::for_each_effect(action,
                                   [&](formalism::ConditionalEffectView<LiftedTag> effect, formalism::OutcomePath /*path*/)
                                   {
                                       if (const auto auxiliary = effect.effect().auxiliary_numeric_effect(); auxiliary.has_value())
                                           reads = reads || reads_durations(auxiliary->fexpr(), functions);
                                   });
    return reads;
}

/// Whether an expression of the domain's actions reads ?duration (a condition, a duration constraint that is no bound, or
/// an effect): then a state may hold values that depend on durations not fixed yet.
inline bool reads_durations(formalism::DomainView domain)
{
    const auto functions = durative_functions(domain);
    if (std::ranges::any_of(functions, [](bool marked) { return marked; }))
        return true;
    const auto none = std::vector<bool>();
    if (reads_durations_in_costs(domain, none))
        return true;
    for (const auto action : domain.actions())
    {
        if (reads_durations(action.condition(), none))
            return true;
        auto effect_reads = false;
        formalism::for_each_effect(action,
                                   [&](formalism::ConditionalEffectView<LiftedTag> effect, formalism::OutcomePath /*path*/)
                                   { effect_reads = effect_reads || reads_durations(effect.condition(), none); });
        if (effect_reads)
            return true;
        if (const auto part = action.temporal_part(); part.has_value())
        {
            if (reads_durations(part->over_all(), none) || reads_durations(part->end_condition(), none))
                return true;
            for (const auto condition : part->timed_effect_start_conditions())
                if (reads_durations(condition, none))
                    return true;
            for (const auto condition : part->timed_effect_over_all_conditions())
                if (reads_durations(condition, none))
                    return true;
        }
    }
    return false;
}

/// What the task asks of an environment (TaskFeatures; alike ground and lifted), as its requirements and its domain's
/// say: a parser sets them from what a task uses (a oneof needs :non-deterministic, a probabilistic effect
/// :probabilistic-effects, a durative action :durative-actions, a timed initial literal :timed-initial-literals), and one
/// built by hand states them itself; whether an expression reads ?duration, its domain's actions say. Only a temporal
/// task's transitions keep a temporal network in their states; elsewhere a state is its facts and numeric values, so
/// outcomes of equal facts are equal.
template<TaskKind Kind>
TaskFeatures task_features(const Task<Kind>& task)
{
    const auto view = task.task();
    const auto requires_kind = [&view](formalism::RequirementKind kind)
    {
        const auto declares = [kind](const auto& requirements) { return std::ranges::find(requirements, kind) != std::ranges::end(requirements); };
        return declares(view.requirements()) || declares(view.domain().requirements());
    };
    const auto temporal = requires_kind(formalism::RequirementKind::DurativeActions) || requires_kind(formalism::RequirementKind::TimedInitialLiterals);
    return TaskFeatures { requires_kind(formalism::RequirementKind::NonDeterministic),
                          requires_kind(formalism::RequirementKind::ProbabilisticEffects) || !view.initial_outcomes().empty(),
                          temporal,
                          temporal && reads_durations(view.domain()),
                          !task.monitors().empty() };
}

/// `task`, unless it is temporal: std::invalid_argument then, for a heuristic named `heuristic` whose relaxation reads no
/// durative action, open action or timed initial literal, and so is not defined on the task's states.
template<TaskKind Kind>
TaskPtr<Kind> non_temporal(TaskPtr<Kind> task, std::string_view heuristic)
{
    if (task_features(*task).temporal)
        throw std::invalid_argument(std::string(heuristic)
                                    + ": the task is temporal (a durative action or a timed initial literal), on whose states the "
                                      "relaxation it computes is not defined.");
    return task;
}

}

#endif
