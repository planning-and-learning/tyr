// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_BUILDER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_SUCCESSORS_SUCCESSOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <optional>
#include <urd/elements/index.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// A deterministic transition's successor as the environment wrote it from a node (SuccessorBuilder<DeterministicTag,
/// Kind>): its state, a builder of the node's state repository, neither closed under the axioms nor registered (find,
/// extend and insert do that, each its own step); its accumulators, what its plan accumulated (the metric reads them); its exact changes
/// to its parent's state; its state repository, whose builders its state and its labeled node's parts are (the
/// environment sets it: a successor written in a worker's repository from a node of another's has the worker's); its
/// parent, the state of the node it was generated from, unpacked (shared where the node holds it registered, so it
/// outlives the node's view); and its label, the
/// transition: borrowed where the environment enumerated it (valid during the callback, kept by interning), its key where
/// a stored one was given; a successor kept beyond its callback holds a borrowed label until it is interned. Whether its
/// state is closed under the axioms (extend, or found registered) is tracked. None of it is set until the environment
/// writes the successor (for_each_successor, successor).
template<TaskKind Kind>
struct SuccessorBuilder<DeterministicTag, Kind>
{
    StateBuilderHandle<Kind> state;
    Accumulators accumulators {};
    StateDelta delta;
    const StateRepository<Kind>* state_repository = nullptr;
    std::optional<SharedStateBuilderView<Kind>> parent {};
    std::variant<urd::index<TransitionVariant>, TransitionLabel<Kind>> label {};
    bool closed = false;

    /// The state repository of its states (std::logic_error before the environment wrote it).
    [[nodiscard]] const StateRepository<Kind>& repository() const;

    /// Without interning: its labeled node, its node its state as it is (closed under the axioms by
    /// AxiomEvaluator::extend, registered nowhere) and its metric, its label its transition made its own (a borrowed
    /// binding copied into a row of the label's own; a stored transition by its key), so it stays valid after the
    /// callback. It is consumed: its state becomes the node's.
    LabeledNodeBuilder<Kind> labeled_node();
};

}

#endif
