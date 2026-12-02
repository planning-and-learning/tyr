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
///   check_action_binding(node, binding), validate_action_binding(binding)
///   for_each_applicable_action_binding(node, filter, callback)   over the evaluated actions
///   ground_action(row), generate(node, binding, state, delta), transition_binding(binding)
///   print_summary(verbosity)
/// and the members definition (task, temporal) and evaluator (transitions, axioms).

template<TaskKind Kind>
ApplicableActions<Kind>::ApplicableActions(SuccessorGenerator<Kind>& generator, const NodeBuilderView<Kind>& node, ActionBindingFilter<Kind> filter) noexcept :
    m_generator(&generator),
    m_node(node),
    m_filter(std::move(filter))
{
}

template<TaskKind Kind>
ApplicableActions<Kind>::ApplicableActions(ApplicableActions&& other) noexcept :
    m_generator(std::exchange(other.m_generator, nullptr)),
    m_node(other.m_node),
    m_filter(std::move(other.m_filter))
{
}

template<TaskKind Kind>
ApplicableActions<Kind>::~ApplicableActions()
{
    if (m_generator != nullptr)
        m_generator->m_evaluated = false;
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
    if (m_evaluated)
        throw std::logic_error("SuccessorGenerator: it holds an evaluation of applicable actions already (an ApplicableActions not gone yet).");
    m_impl->evaluate(node, filter);
    m_evaluated = true;
    return ApplicableActions<Kind>(*this, node, std::move(filter));
}

template<TaskKind Kind>
template<formalism::ActionRowViewConcept Binding>
const typename SuccessorGenerator<Kind>::Source& SuccessorGenerator<Kind>::node_of(const ApplicableActions<Kind>& actions, Binding binding) const
{
    if (actions.m_generator != this)
        throw std::invalid_argument("SuccessorGenerator: the applicable actions are another generator's.");
    if (actions.filter().action.has_value() && *actions.filter().action != action_of(binding))
        throw std::invalid_argument("SuccessorGenerator: the applicable actions were evaluated for another action schema.");
    return actions.node();
}

template<TaskKind Kind>
template<formalism::ActionRowViewConcept Binding>
ActionBindingStatus SuccessorGenerator<Kind>::check_action_binding(const ApplicableActions<Kind>& actions, Binding binding)
{ return m_impl->check_action_binding(node_of(actions, binding), binding); }

template<TaskKind Kind>
void SuccessorGenerator<Kind>::validate_action_binding(ActionBindingView<Kind> binding)
{ m_impl->validate_action_binding(binding); }

template<TaskKind Kind>
formalism::ActionVariantView<GroundTag> SuccessorGenerator<Kind>::ground_action(formalism::ActionRowView binding)
{ return m_impl->ground_action(binding); }

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::for_each_applicable_action_binding(const ApplicableActions<Kind>& actions,
                                                                  const std::function<bool(ActionBindingView<Kind>)>& callback)
{
    if (actions.m_generator != this)
        throw std::invalid_argument("SuccessorGenerator: the applicable actions are another generator's.");
    return m_impl->for_each_applicable_action_binding(actions.node(), actions.filter(), callback);
}

template<TaskKind Kind>
void SuccessorGenerator<Kind>::print_summary(size_t verbosity) const
{ m_impl->print_summary(verbosity); }

template<TaskKind Kind>
const ApplicableActionProgram& SuccessorGenerator<Kind>::action_program() const noexcept
    requires std::same_as<Kind, LiftedTag>
{ return m_impl->definition->action_program; }

template<TaskKind Kind>
const TaskPtr<Kind>& SuccessorGenerator<Kind>::task() const noexcept
{ return m_impl->definition->task; }

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::applicable(const StateBuilderView<Kind>& state)
{
    // Nothing to check where the task has no durative actions.
    if (!m_impl->definition->temporal)
        return true;
    using Policy = TransitionPolicy<Kind, Impl>;
    return over_all_conditions_hold<Policy>(*m_impl, Policy::binder(*m_impl), state);
}

template<TaskKind Kind>
SuccessorBuffers& SuccessorGenerator<Kind>::buffers() noexcept
{ return m_impl->evaluator.transitions.buffers; }

template<TaskKind Kind>
template<typename Recording, formalism::ActionRowViewConcept Binding>
bool SuccessorGenerator<Kind>::write_successor(const ApplicableActions<Kind>& actions, Binding binding, SuccessorBuilder<DeterministicTag, Kind>& out, Recording& recording)
{
    const auto& node = node_of(actions, binding);
    if (!m_impl->definition->temporal)
    {
        out.accumulators = m_impl->generate(node, binding, *out.state, out.delta);
        return m_impl->evaluator.transitions.scheduled;
    }
    using Policy = TransitionPolicy<Kind, Impl>;
    auto written = DeterministicOutcome<Kind> { &out, false };
    action_transition<Policy>(*m_impl,
                              Policy::binder(*m_impl),
                              node,
                              m_impl->transition_binding(binding),
                              recording,
                              writing(m_impl->evaluator.transitions.successor_delta),
                              written);
    return written.written;
}

template<TaskKind Kind>
template<typename Recording>
bool SuccessorGenerator<Kind>::write_end_successor(const Source& node, std::uint32_t open, SuccessorBuilder<DeterministicTag, Kind>& out, Recording& recording)
{
    validate_task(m_impl->definition->task, node);
    using Policy = TransitionPolicy<Kind, Impl>;
    auto written = DeterministicOutcome<Kind> { &out, false };
    end_transition<Policy>(*m_impl, Policy::binder(*m_impl), node, open, recording, writing(m_impl->evaluator.transitions.successor_delta), written);
    return written.written;
}

template<TaskKind Kind>
template<typename Recording>
bool SuccessorGenerator<Kind>::write_timed_literal_successor(const Source& node, SuccessorBuilder<DeterministicTag, Kind>& out, Recording& recording)
{
    validate_task(m_impl->definition->task, node);
    using Policy = TransitionPolicy<Kind, Impl>;
    auto written = DeterministicOutcome<Kind> { &out, false };
    timed_literal_transition(
        m_impl->evaluator.transitions,
        node,
        [&](const Builder& state, TimelineBuilder& parts)
        { return monitor_open_actions<Policy>(*m_impl, Policy::monitor_binder(*m_impl), node.context(), state, parts); },
        recording,
        writing(m_impl->evaluator.transitions.successor_delta),
        written);
    return written.written;
}

template<TaskKind Kind>
template<formalism::ActionRowViewConcept Binding>
bool SuccessorGenerator<Kind>::generate_successor(const ApplicableActions<Kind>& actions, Binding binding, SuccessorBuilder<DeterministicTag, Kind>& out)
{
    auto nothing = NoRecording {};
    return write_successor(actions, binding, out, nothing);
}

template<TaskKind Kind>
template<formalism::ActionRowViewConcept Binding>
bool SuccessorGenerator<Kind>::generate_successor(const ApplicableActions<Kind>& actions,
                                                  Binding binding,
                                                  SuccessorBuilder<DeterministicTag, Kind>& out,
                                                  ScheduleRecorder& recorder)
{ return write_successor(actions, binding, out, recorder); }

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_end_successor(const Source& node, std::uint32_t open, SuccessorBuilder<DeterministicTag, Kind>& out)
{
    auto nothing = NoRecording {};
    return write_end_successor(node, open, out, nothing);
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_end_successor(const Source& node,
                                                      std::uint32_t open,
                                                      SuccessorBuilder<DeterministicTag, Kind>& out,
                                                      ScheduleRecorder& recorder)
{ return write_end_successor(node, open, out, recorder); }

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_timed_literal_successor(const Source& node, SuccessorBuilder<DeterministicTag, Kind>& out)
{
    auto nothing = NoRecording {};
    return write_timed_literal_successor(node, out, nothing);
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_timed_literal_successor(const Source& node, SuccessorBuilder<DeterministicTag, Kind>& out, ScheduleRecorder& recorder)
{ return write_timed_literal_successor(node, out, recorder); }

template<TaskKind Kind>
template<NatureEnvironment E, formalism::ActionRowViewConcept Binding>
void SuccessorGenerator<Kind>::generate_successor(const ApplicableActions<Kind>& actions, Binding binding, urd::builder<Successor<E, Kind>, StateRepository<Kind>>& out)
{
    const auto& node = node_of(actions, binding);
    using Policy = TransitionPolicy<Kind, Impl>;
    auto nothing = NoRecording {};
    action_transition<Policy>(*m_impl, Policy::binder(*m_impl), node, m_impl->transition_binding(binding), nothing, building(node), out);
}

template<TaskKind Kind>
template<NatureEnvironment E>
void SuccessorGenerator<Kind>::generate_end_successor(const Source& node, std::uint32_t open, urd::builder<Successor<E, Kind>, StateRepository<Kind>>& out)
{
    validate_task(m_impl->definition->task, node);
    using Policy = TransitionPolicy<Kind, Impl>;
    auto nothing = NoRecording {};
    end_transition<Policy>(*m_impl, Policy::binder(*m_impl), node, open, nothing, building(node), out);
}

template<TaskKind Kind>
template<NatureEnvironment E>
void SuccessorGenerator<Kind>::generate_timed_literal_successor(const Source& node, urd::builder<Successor<E, Kind>, StateRepository<Kind>>& out)
{
    validate_task(m_impl->definition->task, node);
    using Policy = TransitionPolicy<Kind, Impl>;
    auto nothing = NoRecording {};
    timed_literal_transition(
        m_impl->evaluator.transitions,
        node,
        [&](const Builder& state, TimelineBuilder& parts)
        { return monitor_open_actions<Policy>(*m_impl, Policy::monitor_binder(*m_impl), node.context(), state, parts); },
        nothing,
        building(node),
        out);
}

}  // namespace tyr::planning

#endif
