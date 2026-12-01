// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_LABEL_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_LABEL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"

#include <cstdint>
#include <fmt/format.h>
#include <optional>
#include <stdexcept>
#include <vector>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::planning
{

/// A transition a node offers, borrowed (valid during the callback that receives it): its kind, the action binding it
/// applies or starts (none for an end and for timed initial literals), for an end the position of the open action among
/// its state's, and its case: the side each condition over a value that depends on a duration not fixed yet takes, in
/// the order the transition decides them (1: it holds; a condition past its end does not: SymbolicCasesBuilder), empty where it
/// decides none or none holds.
template<TaskKind Kind>
struct TransitionLabel
{
    TransitionKind kind = TransitionKind::APPLY;
    std::optional<ActionBindingView<Kind>> binding;
    std::uint32_t open = 0;
    std::vector<std::uint8_t> branch {};
};

/// The action binding `transition` applies or starts (std::invalid_argument for a transition of another kind: an end and
/// timed initial literals have none).
template<TaskKind Kind>
const ActionBindingView<Kind>& binding_of(const TransitionLabel<Kind>& transition)
{
    if (!transition.binding.has_value())
        throw std::invalid_argument("transition: only an application and a start have an action binding (an end and timed initial literals have none).");
    return *transition.binding;
}

}

/// A transition written: its kind, and the action binding it applies, starts or ends (none for timed initial literals).
template<tyr::TaskKind Kind>
struct fmt::formatter<tyr::planning::TransitionLabel<Kind>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::planning::TransitionLabel<Kind>& value, fmt::format_context& ctx) const;
};

#endif
