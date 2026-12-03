// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_VIEW_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/transition_data.hpp"

#include <urd/elements/child_view.hpp>
#include <urd/elements/view.hpp>
#include <variant>

/// An action's transition: its action binding.
template<typename V>
struct urd::view_mixin<::tyr::planning::ActionTransition, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto binding() const noexcept { return self().template member<&urd::record_of<V>::binding>(); }
};

/// An end's transition: its action binding and its open action's position.
template<typename V>
struct urd::view_mixin<::tyr::planning::EndTransition, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto binding() const noexcept { return self().template member<&urd::record_of<V>::binding>(); }

    [[nodiscard]] auto open() const noexcept { return self().template member<&urd::record_of<V>::open>(); }
};

/// A transition: the one of its kinds it is (a view of its record: std::visit reads it).
template<typename V>
struct urd::view_mixin<::tyr::planning::TransitionVariant, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto variant() const noexcept { return self().template member<&urd::record_of<V>::variant>(); }
};

namespace tyr::planning
{

/// Calls `f` with the view of the record a transition is (its kind's: an ActionTransition, EndTransition,
/// TimedLiteralTransition or InitialTransition), for any reading of it (a stored one's view, a builder's or a record's).
template<typename Reading, typename F>
decltype(auto) visit_transition(const Reading& transition, F&& f)
{
    return urd::visit_view(transition,
                           [&](const auto& view) -> decltype(auto)
                           { return std::visit([&](const auto& alternative) -> decltype(auto) { return urd::visit_view(alternative, f); }, view.variant()); });
}

}

#endif
