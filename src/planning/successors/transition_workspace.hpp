// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_TRANSITION_WORKSPACE_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_TRANSITION_WORKSPACE_HPP_

#include "outcome_builder.hpp"
#include "outcome_distributions.hpp"
#include "temporal_transitions.hpp"
#include "tyr/declarations.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/happening.hpp"
#include "tyr/planning/successors/effect_binder.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"

#include <cstdint>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>

namespace tyr::planning
{
/// What a successor generator of kind Kind works in while it generates transitions (transitions.hpp), ground and lifted
/// alike: one per worker, its buffers reused.
template<TaskKind Kind>
struct TransitionWorkspace
{
    /// The effect families checked while collecting a transition's firing effects (into its happening's), and the delta of
    /// the successor they were applied to (apply_fired_effects).
    formalism::EffectFamilyList families;
    StateDelta successor_delta;
    /// The outcomes of a transition's choices, built over their bindings, and the picks with theirs.
    OutcomeDistributions<OutcomePick<Kind>> outcome_distributions;
    OutcomeBuilder<Kind> outcome_builder;
    urd::Store<urd::sequence<BoundPick<Kind>>> outcome_picks;
    /// The happening a transition is (what it reads, and what it does: its fired effects), the stepper that adds it to a
    /// timeline, and whether it fit.
    Happening happening;
    TemporalStepper stepper;
    bool scheduled = true;
    /// The buffers it draws while it writes successors.
    SuccessorBuffers buffers;
    /// A start's enabled timed effects and the objects that extend their action binding (none for ground).
    urd::Store<urd::sequence<EnabledEffect>> start_enabled;
    urd::Store<urd::sequence<urd::index<formalism::Object>>> start_enabled_objects;
    /// The objects of the action binding a transition applies (none for ground), and what it applies (BoundEffects): its
    /// action's (or its end's) effects, and its timed ones.
    urd::Store<urd::sequence<urd::index<formalism::Object>>> transition_objects;
    urd::Store<urd::sequence<formalism::ConditionalEffectView<Kind>>> transition_effects;
    urd::Store<urd::sequence<formalism::ConditionalEffectView<Kind>>> timed_transition_effects;
    std::vector<BoundEffects<Kind>> transition_parts;
};
}  // namespace tyr::planning

#endif
