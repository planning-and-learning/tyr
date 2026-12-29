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
///   evaluate(node, state, filter)                    what applicable_actions evaluates (lifted: the program's facts)
///   for_each_applicable_action_binding(node, state, filter, callback)   over the evaluated actions
///   transition_binding(binding)
///   statistics()
/// and the members definition (task, temporal) and evaluator (transitions, axioms); its TransitionPolicy's admit(impl,
/// binding) says whether check_action_binding goes on to the condition and the effects (none), or what it returns.

template<TaskKind Kind>
ApplicableActions<Kind>::ApplicableActions(SuccessorGenerator<Kind>& generator,
                                           const NodeBuilderView<Kind>& node,
                                           const ExtendedStateBuilderView<Kind>& state,
                                           ActionBindingFilter<Kind> filter,
                                           urd::handle<Evaluation> evaluation) noexcept :
    m_generator(&generator),
    m_node(node),
    m_state(state),
    m_filter(std::move(filter)),
    m_evaluation(std::move(evaluation))
{
}

template<TaskKind Kind>
ApplicableActions<Kind>::ApplicableActions(ApplicableActions&& other) noexcept = default;

template<TaskKind Kind>
ApplicableActions<Kind>::~ApplicableActions() = default;

template<TaskKind Kind>
SuccessorGenerator<Kind>::SuccessorGenerator(std::unique_ptr<Impl> impl) noexcept : m_impl(std::move(impl))
{
}

template<TaskKind Kind>
SuccessorGenerator<Kind>::SuccessorGenerator(TaskPtr<Kind> task) : m_impl(std::make_unique<Impl>(std::move(task)))
{
}

template<TaskKind Kind>
SuccessorGeneratorPtr<Kind> SuccessorGenerator<Kind>::create(TaskPtr<Kind> task)
{ return SuccessorGeneratorPtr<Kind>(new SuccessorGenerator<Kind>(std::move(task))); }

template<TaskKind Kind>
SuccessorGenerator<Kind>::~SuccessorGenerator() = default;

template<TaskKind Kind>
SuccessorGeneratorPtr<Kind> SuccessorGenerator<Kind>::make_worker() const
{ return SuccessorGeneratorPtr<Kind>(new SuccessorGenerator<Kind>(std::make_unique<Impl>(m_impl->definition))); }

template<TaskKind Kind>
ApplicableActions<Kind> SuccessorGenerator<Kind>::applicable_actions(const Source& node, const State& state, ActionBindingFilter<Kind> filter)
{
    // The handle first: it gives its evaluation back where evaluating throws.
    auto actions = ApplicableActions<Kind>(*this, node, state, std::move(filter), m_impl->evaluator.evaluations.make_handle(*m_impl->definition));
    m_impl->evaluate(*actions.m_evaluation, actions.node(), actions.state(), actions.filter());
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
    return binding_applies<Kind>(*m_impl, node, actions.state(), m_impl->transition_binding(binding)) ? ActionBindingStatus::APPLICABLE :
                                                                                                        ActionBindingStatus::INAPPLICABLE;
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::for_each_applicable_action_binding(const ApplicableActions<Kind>& actions,
                                                                  const std::function<bool(ActionBindingView<Kind>)>& callback)
{
    if (actions.m_generator != this)
        throw std::invalid_argument("SuccessorGenerator: the applicable actions are another generator's.");
    return m_impl->for_each_applicable_action_binding(*actions.m_evaluation, actions.node(), actions.state(), actions.filter(), callback);
}

template<TaskKind Kind>
std::optional<datalog::ProgramSummary> SuccessorGenerator<Kind>::statistics() const
{ return m_impl->statistics(); }

template<TaskKind Kind>
void SuccessorGenerator<Kind>::absorb_statistics(const SuccessorGenerator& worker)
{ m_impl->absorb_statistics(*worker.m_impl); }

template<TaskKind Kind>
const TaskPtr<Kind>& SuccessorGenerator<Kind>::task() const noexcept
{ return m_impl->definition->task; }

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::applicable(const SharedUnextendedStateBuilderView<Kind>& state, AxiomEvaluator<Kind>& axiom_evaluator)
{
    // Nothing to check where the task has no durative actions.
    if (!m_impl->definition->temporal)
        return true;
    const auto extended = axiom_evaluator.extend(state);
    return over_all_conditions_hold<Kind>(*m_impl, extended) && open_actions_can_end<Kind>(*m_impl, extended);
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
    action_transition<Kind>(*m_impl, node, actions.state(), repository, m_impl->transition_binding(binding), recording, written);
    return written.written;
}

template<TaskKind Kind>
template<typename Recording>
bool SuccessorGenerator<Kind>::write_end_successor(const Source& node,
                                                   const State& state,
                                                   std::uint32_t open,
                                                   const StateRepository<Kind>& repository,
                                                   SuccessorBuilder<DeterministicTag, Kind>& out,
                                                   Recording& recording)
{
    validate_task<Kind>(*m_impl, node);
    auto written = DeterministicOutcome<Kind> { &out, false };
    end_transition<Kind>(*m_impl, node, state, repository, open, recording, written);
    return written.written;
}

template<TaskKind Kind>
template<typename Recording>
bool SuccessorGenerator<Kind>::write_timed_literal_successor(const Source& node,
                                                             const State& state,
                                                             const StateRepository<Kind>& repository,
                                                             SuccessorBuilder<DeterministicTag, Kind>& out,
                                                             Recording& recording)
{
    validate_task<Kind>(*m_impl, node);
    auto written = DeterministicOutcome<Kind> { &out, false };
    timed_literal_transition(
        m_impl->evaluator.transitions,
        node,
        repository,
        [&](TimelineBuilder& timeline) { monitor_open_actions<Kind>(*m_impl, repository, state_context_of(node, state), timeline); },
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
                                                      const State& state,
                                                      std::uint32_t open,
                                                      const StateRepository<Kind>& repository,
                                                      SuccessorBuilder<DeterministicTag, Kind>& out)
{
    auto nothing = NoRecording {};
    return write_end_successor(node, state, open, repository, out, nothing);
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_end_successor(const Source& node,
                                                      const State& state,
                                                      std::uint32_t open,
                                                      const StateRepository<Kind>& repository,
                                                      SuccessorBuilder<DeterministicTag, Kind>& out,
                                                      ScheduleRecorder& recorder)
{ return write_end_successor(node, state, open, repository, out, recorder); }

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_timed_literal_successor(const Source& node,
                                                                const State& state,
                                                                const StateRepository<Kind>& repository,
                                                                SuccessorBuilder<DeterministicTag, Kind>& out)
{
    auto nothing = NoRecording {};
    return write_timed_literal_successor(node, state, repository, out, nothing);
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_timed_literal_successor(const Source& node,
                                                                const State& state,
                                                                const StateRepository<Kind>& repository,
                                                                SuccessorBuilder<DeterministicTag, Kind>& out,
                                                                ScheduleRecorder& recorder)
{ return write_timed_literal_successor(node, state, repository, out, recorder); }

template<TaskKind Kind>
template<NatureEnvironment E, formalism::ActionRowViewConcept Binding>
void SuccessorGenerator<Kind>::generate_successor(const ApplicableActions<Kind>& actions,
                                                  Binding binding,
                                                  const StateRepository<Kind>& repository,
                                                  SuccessorBuilder<E, Kind>& out)
{
    const auto& node = select(actions, binding);
    auto nothing = NoRecording {};
    action_transition<Kind>(*m_impl, node, actions.state(), repository, m_impl->transition_binding(binding), nothing, out);
}

template<TaskKind Kind>
template<NatureEnvironment E>
void SuccessorGenerator<Kind>::generate_end_successor(const Source& node,
                                                      const State& state,
                                                      std::uint32_t open,
                                                      const StateRepository<Kind>& repository,
                                                      SuccessorBuilder<E, Kind>& out)
{
    validate_task<Kind>(*m_impl, node);
    auto nothing = NoRecording {};
    end_transition<Kind>(*m_impl, node, state, repository, open, nothing, out);
}

template<TaskKind Kind>
template<NatureEnvironment E>
void SuccessorGenerator<Kind>::generate_timed_literal_successor(const Source& node,
                                                                const State& state,
                                                                const StateRepository<Kind>& repository,
                                                                SuccessorBuilder<E, Kind>& out)
{
    validate_task<Kind>(*m_impl, node);
    auto nothing = NoRecording {};
    timed_literal_transition(
        m_impl->evaluator.transitions,
        node,
        repository,
        [&](TimelineBuilder& timeline) { monitor_open_actions<Kind>(*m_impl, repository, state_context_of(node, state), timeline); },
        nothing,
        out);
}

template<TaskKind Kind>
bool SuccessorGenerator<Kind>::generate_initial_successor(const Source& node,
                                                          const StateRepository<Kind>& repository,
                                                          SuccessorBuilder<DeterministicTag, Kind>& out)
{
    validate_task<Kind>(*m_impl, node);
    auto written = DeterministicOutcome<Kind> { &out, false };
    initial_transition(node, repository, written);
    return written.written;
}

template<TaskKind Kind>
template<NatureEnvironment E>
void SuccessorGenerator<Kind>::generate_initial_successor(const Source& node, const StateRepository<Kind>& repository, SuccessorBuilder<E, Kind>& out)
{
    validate_task<Kind>(*m_impl, node);
    initial_transition(node, repository, out);
}

}  // namespace tyr::planning

#endif
