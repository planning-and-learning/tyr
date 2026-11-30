// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/tasks/ground/task.hpp"

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_index.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/successors/monitor_program.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/lifted/task_grounder.hpp"

#include <memory>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
StaticState::StaticState(formalism::AtomListView<GroundTag, formalism::StaticTag> atoms,
                         formalism::FunctionTermValueListView<GroundTag, formalism::StaticTag> fterm_values)
{
    for (const auto atom : atoms)
        m_atoms.insert(atom.index());

    for (const auto fterm_value : fterm_values)
        m_numeric_variables.insert_or_assign(fterm_value.fterm().index(), fterm_value.value());
}

template<TaskKind Kind>
StaticState::StaticState(formalism::TaskView<Kind> task) :
    StaticState(task.template atoms<formalism::StaticTag>(), task.template fterm_values<formalism::StaticTag>())
{
}

template StaticState::StaticState(formalism::TaskView<GroundTag> task);
template StaticState::StaticState(formalism::TaskView<LiftedTag> task);

namespace
{
/// The total-time function a ground expression reads, if any.
std::optional<urd::index<formalism::Function<formalism::AuxiliaryTag>>> total_time_in(formalism::FunctionExpressionView<GroundTag> expression)
{
    return std::visit(
        [&]<typename E>(const E& part) -> std::optional<urd::index<formalism::Function<formalism::AuxiliaryTag>>>
        {
            if constexpr (std::same_as<E, formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag>>)
            {
                if (is_total_time(part.function().name()))
                    return part.function().index();
                return std::nullopt;
            }
            else if constexpr (std::same_as<E, formalism::UnaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                return total_time_in(part.operand());
            }
            else if constexpr (std::same_as<E, formalism::BinaryOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                if (const auto left = total_time_in(part.left_operand()); left.has_value())
                    return left;
                return total_time_in(part.right_operand());
            }
            else if constexpr (std::same_as<E, formalism::MultiOperatorView<GroundTag, formalism::ArithmeticOperatorKind>>)
            {
                for (const auto operand : part.operands())
                    if (const auto found = total_time_in(operand); found.has_value())
                        return found;
                return std::nullopt;
            }
            else
            {
                return std::nullopt;
            }
        },
        expression);
}

/// The task's total-time function, if it has one: its domain's, or the one its metric reads (an auxiliary function of a
/// temporal domain, which PDDL declares for it).
template<typename TaskView>
std::optional<urd::index<formalism::Function<formalism::AuxiliaryTag>>> total_time_of(TaskView task)
{
    for (const auto function : task.domain().auxiliary_functions())
        if (is_total_time(function.name()))
            return function.index();
    if (const auto metric = task.metric(); metric.has_value())
        return total_time_in(metric->fexpr());
    return std::nullopt;
}

/// The accumulator the task's metric is where it is one alone (total-cost without a metric), given its total-time
/// function.
template<typename TaskView>
std::optional<MetricAccumulator> metric_accumulator_of(TaskView task, std::optional<urd::index<formalism::Function<formalism::AuxiliaryTag>>> total_time)
{
    const auto metric = task.metric();
    if (!metric.has_value())
        return MetricAccumulator::TOTAL_COST;
    const auto fexpr = metric->fexpr();
    if (const auto* term = std::get_if<formalism::FunctionTermView<GroundTag, formalism::AuxiliaryTag>>(&fexpr); term != nullptr)
        return total_time.has_value() && *total_time == term->function().index() ? MetricAccumulator::TOTAL_TIME : MetricAccumulator::TOTAL_COST;
    return std::nullopt;
}

/// The ground function term (reward) of PPDDL, where the task gives it an initial value.
template<typename TaskView>
std::optional<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>> reward_of(TaskView task)
{
    for (const auto value : task.fluent_fterm_values())
        if (std::string_view(value.fterm().function().name()) == "reward" && value.fterm().function().arity() == 0)
            return value.fterm().index();
    return std::nullopt;
}

/// A writable layer over a formalism task's frozen repository. The layers do not own their parents: the Task does,
/// through m_task, which it declares first and so destroys last.
template<TaskKind Kind>
formalism::RepositoryPtr layer_over(const formalism::PlanningTask<Kind>& task)
{ return std::make_shared<formalism::Repository>(task.repository().get()); }
}

Task<LiftedTag>::Task(formalism::PlanningTask<LiftedTag> task) :
    m_task(std::move(task)),
    m_repository(layer_over(m_task)),
    m_fdr_context(std::make_shared<formalism::FDRContext>(m_task.fdr_context().get(), m_repository)),
    m_static_state(m_task.task()),
    m_total_time(total_time_of(m_task.task())),
    m_metric_accumulator(metric_accumulator_of(m_task.task(), m_total_time)),
    m_has_metric(m_task.task().metric().has_value()),
    m_reward(reward_of(m_task.task())),
    m_monitors(std::make_shared<MonitorProgram>(*this))
{
}

TaskPtr<LiftedTag> Task<LiftedTag>::create(formalism::PlanningTask<LiftedTag> task) { return std::make_shared<Task<LiftedTag>>(std::move(task)); }

GroundTaskInstantiationResult Task<LiftedTag>::instantiate_ground_task(ygg::ExecutionContext& execution_context, const GroundTaskInstantiationOptions& options)
{ return tyr::planning::instantiate_ground_task(*this, execution_context, options); }

// Defined here, not in the header: reading the task's records instantiates the repository's reads, which every source
// including the header would compile again.
bool Task<LiftedTag>::has_axioms() const noexcept { return !task().axioms().empty() || !domain().domain().axioms().empty(); }

Task<GroundTag>::Task(formalism::PlanningTask<GroundTag> task) :
    m_task(std::move(task)),
    m_repository(layer_over(m_task)),
    m_fdr_context(std::make_shared<formalism::FDRContext>(m_task.fdr_context().get(), m_repository)),
    m_static_state(m_task.task()),
    m_total_time(total_time_of(m_task.task())),
    m_metric_accumulator(metric_accumulator_of(m_task.task(), m_total_time)),
    m_has_metric(m_task.task().metric().has_value()),
    m_reward(reward_of(m_task.task())),
    m_monitors(std::make_shared<MonitorProgram>(*this))
{
}

bool Task<GroundTag>::has_axioms() const noexcept { return !task().ground_axioms().empty(); }

template<TaskKind Kind>
formalism::OptimizationDirection direction_of(const Task<Kind>& task)
{
    const auto metric = task.task().metric();
    return metric.has_value() ? metric->optimization_direction() : formalism::OptimizationDirection::Minimize;
}

template<TaskKind Kind>
Accumulators search_accumulators(const Task<Kind>& task, ygg::float_t g)
{
    const auto accumulator = task.metric_accumulator();
    if (!accumulator.has_value())
        return Accumulators {};
    return *accumulator == MetricAccumulator::TOTAL_TIME ? Accumulators { 0, g } : Accumulators { g, 0 };
}

template Accumulators search_accumulators(const Task<GroundTag>& task, ygg::float_t g);
template Accumulators search_accumulators(const Task<LiftedTag>& task, ygg::float_t g);

template formalism::OptimizationDirection direction_of(const Task<GroundTag>& task);
template formalism::OptimizationDirection direction_of(const Task<LiftedTag>& task);

}
