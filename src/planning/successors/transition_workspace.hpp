// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_TRANSITION_WORKSPACE_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_TRANSITION_WORKSPACE_HPP_

#include "outcome_builder.hpp"
#include "outcome_distributions.hpp"
#include "temporal_transitions.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/effect_binder.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/planning/states/happening.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/successors/fired_effects.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"

#include <cstdint>
#include <memory>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>

namespace tyr::planning
{
/// FDR facts, as a condition's positive or negative ones.
using FactList = urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>>;

/// What a successor generator of kind Kind works in while it generates transitions (transitions.hpp), ground and lifted
/// alike: one per worker, its buffers reused.
template<TaskKind Kind>
struct TransitionWorkspace
{
    /// The effect families checked while collecting a transition's firing effects (into its happening's).
    formalism::EffectFamilyList families;
    /// The outcomes of a transition's choices, built over their bindings, and the picks with theirs.
    OutcomeDistributions<OutcomePick<Kind>> outcome_distributions;
    OutcomeBuilder<Kind> outcome_builder;
    urd::Store<urd::sequence<formalism::BoundPick<Kind>>> outcome_picks;
    /// The happening a transition is (what it reads, and what it does: its fired effects), and the stepper that adds it to
    /// a timeline.
    Happening happening;
    TemporalStepper stepper;
    /// The buffers it draws while it writes successors.
    SuccessorBuffers buffers;
    /// A start's enabled timed effects and the objects that extend their action binding (none for ground).
    urd::Store<urd::sequence<EnabledEffect>> start_enabled;
    urd::Store<urd::sequence<urd::index<formalism::Object>>> start_enabled_objects;
    /// The objects of the action binding a transition applies (none for ground), and what it applies (BoundEffects): its
    /// action's (or its end's) effects, and its timed ones.
    urd::Store<urd::sequence<urd::index<formalism::Object>>> transition_objects;
    urd::Store<urd::sequence<formalism::BoundEffects<Kind>>> transition_parts;
    /// Per open action of the state open_actions_can_end checks: what its end writes in every state, and its over-all
    /// condition's positive and negative facts.
    urd::Store<urd::sequence<FiredEffects>> end_writes;
    urd::Store<urd::sequence<FactList>> over_all_positives;
    urd::Store<urd::sequence<FactList>> over_all_negatives;
};

/// The evaluations of applicable actions a generator keeps, one per live ApplicableActions: each made once (over the
/// generator's definition), and idle again once its handle is gone. It starts with one, the evaluation transitions read
/// before any handle selects one.
template<typename Evaluation>
class EvaluationPool
{
public:
    template<typename Definition>
    explicit EvaluationPool(const Definition& definition)
    {
        m_all.push_back(std::make_unique<Evaluation>(definition));
        m_idle.push_back(m_all.back().get());
    }

    /// An idle evaluation, made over `definition` where none is idle.
    template<typename Definition>
    Evaluation& acquire(const Definition& definition)
    {
        if (m_idle.empty())
        {
            m_all.push_back(std::make_unique<Evaluation>(definition));
            return *m_all.back();
        }
        auto* evaluation = m_idle.back();
        m_idle.pop_back();
        return *evaluation;
    }

    /// `evaluation` (acquired) idle again.
    void release(Evaluation& evaluation) { m_idle.push_back(&evaluation); }

    [[nodiscard]] Evaluation& first() noexcept { return *m_all.front(); }

    /// Every evaluation made.
    [[nodiscard]] const urd::Store<urd::sequence<std::unique_ptr<Evaluation>>>& all() const noexcept { return m_all; }

private:
    urd::Store<urd::sequence<std::unique_ptr<Evaluation>>> m_all;
    urd::Store<urd::sequence<Evaluation*>> m_idle;
};

}  // namespace tyr::planning

#endif
