// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_APPLICABILITY_DECL_HPP_
#define TYR_PLANNING_SUCCESSORS_APPLICABILITY_DECL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/extended_state_view.hpp"
#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"
#include "tyr/planning/states/storages/atom_storage_view.hpp"
#include "tyr/planning/states/storages/fact_storage_view.hpp"
#include "tyr/planning/states/storages/numeric_storage_view.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/states/timeline_view.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <urd/elements/pack.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// What evaluating an expression reads of a state: its task, its storages (its fluent facts, numeric values and agenda, each
/// a view through its state repository), the accumulators of the plan reaching it (what a metric reads), and the value
/// of ?duration where a durative action being applied fixed it. The state must outlive the context.
template<TaskKind Kind>
class StateContext
{
public:
    /// From the view of a state's builder (registered or being built): its storages, through its getters.
    template<urd::BuilderView V>
    StateContext(const Task<Kind>& task, const V& state, Accumulators accumulators = {}) :
        StateContext(task, state.fact_storage(), state.numeric_storage(), state.timeline(), accumulators)
    {
    }

    /// From a state being built (its builder), read through its state repository.
    StateContext(const StateRepository<Kind>& repository, const UnextendedStateBuilder<Kind>& state, Accumulators accumulators = {}) :
        StateContext(*repository.task(), UnextendedStateBuilderView<Kind>(&state, &repository), accumulators)
    {
    }

    [[nodiscard]] const Task<Kind>& task() const noexcept { return *m_task; }

    [[nodiscard]] const FactStorageBuilderView<Kind>& fact_storage() const noexcept { return m_fact_storage; }

    [[nodiscard]] const NumericStorageBuilderView<Kind>& numeric_storage() const noexcept { return m_numeric_storage; }

    /// Its timeline: its open durative actions, its temporal network, its values over durations not fixed yet.
    [[nodiscard]] const TimelineBuilderView& timeline() const noexcept { return m_timeline; }

    [[nodiscard]] const Accumulators& accumulators() const noexcept { return m_accumulators; }

    [[nodiscard]] Accumulators& accumulators() noexcept { return m_accumulators; }

    /// Whether the fluent function term `fterm` has a value (a number its numeric storage holds).
    [[nodiscard]] bool has_value(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm) const
    { return !std::isnan(m_numeric_storage.get(fterm)); }

    /// ?duration: the duration the start of the durative action being applied fixed (none elsewhere).
    [[nodiscard]] std::optional<ygg::float_t> duration() const noexcept { return m_duration; }

    /// This context with ?duration `duration`.
    [[nodiscard]] StateContext with_duration(ygg::float_t duration) const
    {
        auto result = *this;
        result.m_duration = duration;
        return result;
    }

private:
    StateContext(const Task<Kind>& task,
                 FactStorageBuilderView<Kind> fact_storage,
                 NumericStorageBuilderView<Kind> numeric_storage,
                 TimelineBuilderView timeline,
                 Accumulators accumulators) :
        m_task(&task),
        m_fact_storage(fact_storage),
        m_numeric_storage(numeric_storage),
        m_timeline(timeline),
        m_accumulators(accumulators),
        m_duration(std::nullopt)
    {
    }

    const Task<Kind>* m_task;
    FactStorageBuilderView<Kind> m_fact_storage;
    NumericStorageBuilderView<Kind> m_numeric_storage;
    TimelineBuilderView m_timeline;
    Accumulators m_accumulators;
    std::optional<ygg::float_t> m_duration;
};

/// What a condition reads of a state: a StateContext, and its derived atoms.
template<TaskKind Kind>
class ExtendedStateContext : public StateContext<Kind>
{
public:
    template<ExtendedStateViewConcept<Kind> V>
    ExtendedStateContext(const Task<Kind>& task, const V& state, Accumulators accumulators = {}) :
        StateContext<Kind>(task, state, accumulators),
        m_atom_storage(state.atom_storage())
    {
    }

    /// `context` with the derived atoms `atom_storage`, which must outlive it as the state must.
    ExtendedStateContext(const StateContext<Kind>& context, AtomStorageBuilderView<Kind> atom_storage) :
        StateContext<Kind>(context),
        m_atom_storage(atom_storage)
    {
    }

    [[nodiscard]] const AtomStorageBuilderView<Kind>& atom_storage() const noexcept { return m_atom_storage; }

    /// This context with ?duration `duration`.
    [[nodiscard]] ExtendedStateContext with_duration(ygg::float_t duration) const
    { return ExtendedStateContext(StateContext<Kind>::with_duration(duration), m_atom_storage); }

private:
    AtomStorageBuilderView<Kind> m_atom_storage;
};

/// The kind of the elements a context evaluates: a state context ground ones (it reads them in its state), an
/// ApplicabilityContext lifted ones (it grounds them while it reads them).
template<typename C>
struct ElementKind
{
    static constexpr bool defined = false;
};

template<TaskKind Kind>
struct ElementKind<StateContext<Kind>>
{
    static constexpr bool defined = true;
    using type = GroundTag;
};

template<TaskKind Kind>
struct ElementKind<ExtendedStateContext<Kind>> : ElementKind<StateContext<Kind>>
{
};

template<typename C>
using element_kind_t = typename ElementKind<C>::type;

/// A context applicability evaluates elements in.
template<typename C>
concept EvaluationContext = ElementKind<C>::defined;

/// One that reads ground elements in its state.
template<typename C>
concept StateEvaluationContext = EvaluationContext<C> && std::same_as<element_kind_t<C>, GroundTag>;

/// The state a context reads: a state context is its own.
template<TaskKind Kind>
const StateContext<Kind>& state_context_of(const StateContext<Kind>& context) noexcept
{ return context; }  // NOLINT(bugprone-return-const-ref-from-parameter): the identity on the caller's own context

}

#endif
