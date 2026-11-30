// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_CONCEPTS_HPP_
#define TYR_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_CONCEPTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"

#include <concepts>
#include <cstdint>
#include <functional>
#include <optional>
#include <type_traits>
#include <urd/elements/builder.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>

namespace tyr::planning
{

/// Result of checking an offered tuple without publishing its action binding.
enum class ActionBindingStatus : std::uint8_t
{
    APPLICABLE,
    OUTSIDE_PARAMETER_DOMAIN,
    INAPPLICABLE
};

/// Ground enumeration borrows compiled bindings; lifted enumeration borrows reusable binding data.
template<TaskKind Kind>
using ActionBindingView = std::conditional_t<std::same_as<Kind, GroundTag>, formalism::ActionRowView, formalism::ActionRowBuilderView>;

/// The action schema a lifted binding names: an interned row's relation, or a borrowed binding's (a builder's), which is
/// the interned schema it was staged with (std::bad_variant_access where it is not interned).
/// Whether a binding reads its relation as an action view (an interned row, a record's borrowed view).
template<typename Binding>
concept ReadsActionView = requires(const Binding& binding) {
    { binding.relation() } -> std::same_as<formalism::ActionVariantView<LiftedTag>>;
};

template<typename Binding>
formalism::ActionVariantView<LiftedTag> action_of(const Binding& binding)
{
    if constexpr (ReadsActionView<Binding>)
        return binding.relation();
    else
        return urd::interned_view(binding.relation());
}

/// Which applicable bindings an enumeration reports: those of `action` (all actions where none is given), each condition
/// matching candidate first inspected by `accept` where given (before effect compatibility is checked; a rejected one is
/// not reported), and `stop`, where given, polled before enumeration and before each candidate (true ends it).
template<TaskKind Kind>
struct ActionBindingFilter
{
    std::optional<formalism::ActionVariantView<LiftedTag>> action;
    std::function<bool(ActionBindingView<Kind>)> accept;
    std::function<bool()> stop;
};

/// Borrowed lists append distinct builders without invalidating previous outputs or the source.
/// Callers keep those builders alive and unchanged for as long as their views are used.
template<TaskKind Kind>
using SuccessorBuilders = urd::Store<urd::sequence<urd::builder<State<Kind>, StateRepository<Kind>>>, urd::stable_refs>;

}

#endif
