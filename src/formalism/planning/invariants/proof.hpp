// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INVARIANTS_PROOF_HPP_
#define TYR_FORMALISM_PLANNING_INVARIANTS_PROOF_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/invariant_builder.hpp"
#include "utils.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <urd/elements/data.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::invariant
{

/// The add effect that threatens a candidate: its action (by position), its conditional effect (one of the action's or of an
/// outcome of its choices), and its literal (by position in the effect's literal list).
struct Threat
{
    std::size_t op_index;
    ConditionalEffectView<LiftedTag> effect;
    std::size_t add_index;
};

enum class ProofStatus : std::uint8_t
{
    Proven,
    TooHeavy,
    UnbalancedAddEffect
};

struct ProofResult
{
    ProofStatus status = ProofStatus::Proven;
    std::optional<Threat> threat;
};

/// Whether the candidate holds in every reachable state (Helmert 2009): no action can add two of its atoms, and every add
/// is balanced. A durative action is checked as its start and its end, snap actions in the order a plan's happenings
/// apply them (see proof.cpp: an end is balanced by its start's deletes too); a timed effect's add is never balanced.
ProofResult prove_invariant(const urd::builder<Invariant, Repository>& inv, const urd::Store<urd::sequence<ActionVariantView<LiftedTag>>>& ops);

/// Whether a delete literal of the effect is overridden by an add literal of the same atom in it: PDDL's add-after-delete
/// semantics adds that atom, so the delete balances nothing (literals with the same condition share one conditional
/// effect, and Fast Downward's parser drops such a delete).
bool is_overridden_delete(ConditionalEffectView<LiftedTag> effect, LiteralView<LiftedTag, FluentTag> literal);

}

#endif
