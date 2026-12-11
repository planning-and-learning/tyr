// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_IMPL_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_IMPL_HPP_

#include "transitions.hpp"
#include "tyr/planning/successors/successor_generator.hpp"

#include <cstdint>
#include <memory>
#include <span>
#include <stdexcept>
#include <utility>

namespace tyr::planning
{
/// The members of SuccessorGenerator<Kind>, written once: each generator's source includes this after its Impl and its
/// TransitionPolicy, and instantiates the class (template class SuccessorGenerator<Kind>). Where the kinds differ, a
/// member forwards to the Impl, which both give the same operations:
///
///   Impl(task, execution context), Impl(definition, execution context)
///   evaluate(node, filter)                    what applicable_actions evaluates (lifted: the program's facts)
///   for_each_applicable_action_binding(node, filter, callback)   over the evaluated actions
///   transition_binding(binding)
///   print_summary(verbosity)
/// and the members definition (task, temporal) and evaluator (transitions, axioms); its TransitionPolicy's admit(impl,
/// binding) says whether check_action_binding goes on to the condition and the effects (none), or what it returns.

template<TaskKind Kind>
ApplicableActions<Kind>::ApplicableActions(SuccessorGenerator<Kind>& generator,
                                           const NodeBuilderView<Kind>& node,
                                           ActionBindingFilter<Kind> filter,
                                           Evaluation& evaluation) noexcept :
    m_generator(&generator),
    m_node(node),
    m_filter(std::move(filter)),
    m_evaluation(&evaluation)
{
}

template<TaskKind Kind>
ApplicableActions<Kind>::ApplicableActions(ApplicableActions&& other) noexcept :
    m_generator(std::exchange(other.m_generator, nullptr)),
    m_node(other.m_node),
    m_filter(std::move(other.m_filter)),
    m_evaluation(other.m_evaluation)
{
}

template<TaskKind Kind>
ApplicableActions<Kind>::~ApplicableActions()
{
    if (m_generator != nullptr)
        m_generator->m_impl->evaluator.evaluations.release(*m_evaluation);
}

template<TaskKind Kind>
SuccessorGenerator<Kind>::SuccessorGenerator(std::unique_ptr<Impl> impl) noexcept : m_impl(std::move(impl))
{
}

template<TaskKind Kind>
SuccessorGenerator<Kind>::SuccessorGenerator(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context) :
    m_impl(std::make_unique<Impl>(std::move(task), std::move(execution_context)))
{
}

template<TaskKind Kind>
SuccessorGeneratorPtr<Kind> SuccessorGenerator<Kind>::create(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context)
{ return SuccessorGeneratorPtr<Kind>(new SuccessorGenerator<Kind>(std::move(task), std::move(execution_context))); }

template<TaskKind Kind>
SuccessorGenerator<Kind>::~SuccessorGenerator() = default;

template<TaskKind Kind>
SuccessorGeneratorPtr<Kind> SuccessorGenerator<Kind>::make_worker(ygg::ExecutionContextPtr execution_context) const
{ return SuccessorGeneratorPtr<Kind>(new SuccessorGenerator<Kind>(std::make_unique<Impl>(m_impl->definition, std::move(execution_context)))); }

template<TaskKind Kind>
ApplicableActions<Kind> SuccessorGenerator<Kind>::applicable_actions(const Source& node, ActionBindingFilter<Kind> filter)
{
    // The handle first: it gives its evaluation back where evaluating throws.
    auto actions = ApplicableActions<Kind>(*this, node, std::move(filter), m_impl->evaluator.evaluations.acquire(*m_impl->definition));
    m_impl->evaluate(*actions.m_evaluation, actions.node(), actions.filter());
    return actions;
}

template<TaskKind Kind>
template<formalism::ActionRowViewConcept Binding>
const typename SuccessorGenerator<Kind>::Source& SuccessorGenerator<Kind>::node_of(const ApplicableActions<Kind>& actions, Binding binding) const
{
    if (actions.m_generator != this)
        throw std::invalid_argument("SuccessorGenerator: the applicable actions are another generator's.");
    if (actions.filter().action.has_value() && *actions.filter().action != formalism::action_of(binding))
        throw std::invalid_argument("SuccessorGenerator: the applicable actions were evaluated for another action schema.");
    return actions.node();
}

template<TaskKind Kind>
template<formalism::ActionRowViewConcept Binding>
const typename SuccessorGenerator<Kind>::Source& SuccessorGenerator<Kind>::select(const ApplicableActions<Kind>& actions, Binding binding)
{
    const auto& node = node_of(actions, binding);
    m_impl->select(*actions.m_evaluation);
    return node;
}

template<TaskKind Kind>
template<formalism::ActionRowViewConcept Binding>
ActionBindingStatus SuccessorGenerator<Kind>::check_action_binding(const ApplicableActions<Kind>& actions, Binding binding)
{
    const auto& node = select(actions, binding);
    using Policy = TransitionPolicy<Kind, Impl>;
    // The kind's admission first (its objects, and what it binds), then the condition and the effects that fire.
    if (const auto rejected = Policy::admit(*m_impl, binding); rejected.has_value())
        return *rejected;
    return binding_applies<Kind>(*m_impl, node, m_impl->transition_binding(binding)) ? ActionBindingStatus::APPLICABLE : ActionBindingStatus::INAPPLICABLE;
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::for_each_applicable_action_binding(const ApplicableActions<Kind>& actions,
                                                                  const std::function<bool(ActionBindingView<Kind>)>& callback)
{
    if (actions.m_generator != this)
        throw std::invalid_argument("SuccessorGenerator: the applicable actions are another generator's.");
    return m_impl->for_each_applicable_action_binding(*actions.m_evaluation, actions.node(), actions.filter(), callback);
}

template<TaskKind Kind>
void SuccessorGenerator<Kind>::print_summary(size_t verbosity) const
{ m_impl->print_summary(verbosity); }

template<TaskKind Kind>
void SuccessorGenerator<Kind>::absorb_statistics(const SuccessorGenerator& worker)
{ m_impl->absorb_statistics(*worker.m_impl); }

template<TaskKind Kind>
const TaskPtr<Kind>& SuccessorGenerator<Kind>::task() const noexcept
{ return m_impl->definition->task; }

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::applicable(const StateBuilderView<Kind>& state)
{
    // Nothing to check where the task has no durative actions.
    if (!m_impl->definition->temporal)
        return true;
    if (!over_all_conditions_hold<Kind>(*m_impl, state))
        return false;
    return open_actions_can_end<Kind>(*m_impl, state);
}

template<TaskKind Kind>
template<typename Recording, formalism::ActionRowViewConcept Binding>
bool SuccessorGenerator<Kind>::write_successor(const ApplicableActions<Kind>& actions,
                                               Binding binding,
                                               const StateRepository<Kind>& repository,
                                               SuccessorBuilder<DeterministicTag, Kind>& out,
                                               Recording& recording)
{
    const auto& node = select(actions, binding);
    auto written = DeterministicOutcome<Kind> { &out, false };
    action_transition<Kind>(*m_impl, node, repository, m_impl->transition_binding(binding), recording, written);
    return written.written;
}

template<TaskKind Kind>
template<typename Recording>
bool SuccessorGenerator<Kind>::write_end_successor(const Source& node,
                                                   std::uint32_t open,
                                                   const StateRepository<Kind>& repository,
                                                   SuccessorBuilder<DeterministicTag, Kind>& out,
                                                   Recording& recording)
{
    validate_task(m_impl->definition->task, node);
    auto written = DeterministicOutcome<Kind> { &out, false };
    end_transition<Kind>(*m_impl, node, repository, open, recording, written);
    return written.written;
}

template<TaskKind Kind>
template<typename Recording>
bool SuccessorGenerator<Kind>::write_timed_literal_successor(const Source& node,
                                                             const StateRepository<Kind>& repository,
                                                             SuccessorBuilder<DeterministicTag, Kind>& out,
                                                             Recording& recording)
{
    validate_task(m_impl->definition->task, node);
    auto written = DeterministicOutcome<Kind> { &out, false };
    timed_literal_transition(
        m_impl->evaluator.transitions,
        node,
        repository,
        [&](const Builder& state, TimelineBuilder& parts) { return monitor_open_actions<Kind>(*m_impl, repository, state, parts); },
        recording,
        written);
    return written.written;
}

template<TaskKind Kind>
template<formalism::ActionRowViewConcept Binding>
bool SuccessorGenerator<Kind>::generate_successor(const ApplicableActions<Kind>& actions,
                                                  Binding binding,
                                                  const StateRepository<Kind>& repository,
                                                  SuccessorBuilder<DeterministicTag, Kind>& out)
{
    auto nothing = NoRecording {};
    return write_successor(actions, binding, repository, out, nothing);
}

template<TaskKind Kind>
template<formalism::ActionRowViewConcept Binding>
bool SuccessorGenerator<Kind>::generate_successor(const ApplicableActions<Kind>& actions,
                                                  Binding binding,
                                                  const StateRepository<Kind>& repository,
                                                  SuccessorBuilder<DeterministicTag, Kind>& out,
                                                  ScheduleRecorder& recorder)
{ return write_successor(actions, binding, repository, out, recorder); }

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_end_successor(const Source& node,
                                                      std::uint32_t open,
                                                      const StateRepository<Kind>& repository,
                                                      SuccessorBuilder<DeterministicTag, Kind>& out)
{
    auto nothing = NoRecording {};
    return write_end_successor(node, open, repository, out, nothing);
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_end_successor(const Source& node,
                                                      std::uint32_t open,
                                                      const StateRepository<Kind>& repository,
                                                      SuccessorBuilder<DeterministicTag, Kind>& out,
                                                      ScheduleRecorder& recorder)
{ return write_end_successor(node, open, repository, out, recorder); }

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_timed_literal_successor(const Source& node,
                                                                const StateRepository<Kind>& repository,
                                                                SuccessorBuilder<DeterministicTag, Kind>& out)
{
    auto nothing = NoRecording {};
    return write_timed_literal_successor(node, repository, out, nothing);
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_timed_literal_successor(const Source& node,
                                                                const StateRepository<Kind>& repository,
                                                                SuccessorBuilder<DeterministicTag, Kind>& out,
                                                                ScheduleRecorder& recorder)
{ return write_timed_literal_successor(node, repository, out, recorder); }

template<TaskKind Kind>
template<NatureEnvironment E, formalism::ActionRowViewConcept Binding>
void SuccessorGenerator<Kind>::generate_successor(const ApplicableActions<Kind>& actions,
                                                  Binding binding,
                                                  const StateRepository<Kind>& repository,
                                                  SuccessorBuilder<E, Kind>& out)
{
    const auto& node = select(actions, binding);
    auto nothing = NoRecording {};
    action_transition<Kind>(*m_impl, node, repository, m_impl->transition_binding(binding), nothing, out);
}

template<TaskKind Kind>
template<NatureEnvironment E>
void SuccessorGenerator<Kind>::generate_end_successor(const Source& node,
                                                      std::uint32_t open,
                                                      const StateRepository<Kind>& repository,
                                                      SuccessorBuilder<E, Kind>& out)
{
    validate_task(m_impl->definition->task, node);
    auto nothing = NoRecording {};
    end_transition<Kind>(*m_impl, node, repository, open, nothing, out);
}

template<TaskKind Kind>
template<NatureEnvironment E>
void SuccessorGenerator<Kind>::generate_timed_literal_successor(const Source& node, const StateRepository<Kind>& repository, SuccessorBuilder<E, Kind>& out)
{
    validate_task(m_impl->definition->task, node);
    auto nothing = NoRecording {};
    timed_literal_transition(
        m_impl->evaluator.transitions,
        node,
        repository,
        [&](const Builder& state, TimelineBuilder& parts) { return monitor_open_actions<Kind>(*m_impl, repository, state, parts); },
        nothing,
        out);
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_initial_successor(const Source& node,
                                                          const StateRepository<Kind>& repository,
                                                          SuccessorBuilder<DeterministicTag, Kind>& out)
{
    validate_task(m_impl->definition->task, node);
    auto written = DeterministicOutcome<Kind> { &out, false };
    initial_transition(node, repository, written);
    return written.written;
}

template<TaskKind Kind>
template<NatureEnvironment E>
void SuccessorGenerator<Kind>::generate_initial_successor(const Source& node, const StateRepository<Kind>& repository, SuccessorBuilder<E, Kind>& out)
{
    validate_task(m_impl->definition->task, node);
    initial_transition(node, repository, out);
}

}  // namespace tyr::planning

#endif
