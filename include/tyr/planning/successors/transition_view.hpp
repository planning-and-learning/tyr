// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_VIEW_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_VIEW_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include <optional>
#include <urd/elements/child.hpp>
#include <urd/elements/view.hpp>
#include <utility>
#include <variant>

/// An action's transition: its action binding.
template<typename V>
struct urd::view_mixin<::tyr::planning::ActionTransition, V>
{
    [[nodiscard]] auto binding() const noexcept { return member<&record_of<V>::binding>(*this); }
};

/// An end's transition: its action binding and its open action's position.
template<typename V>
struct urd::view_mixin<::tyr::planning::EndTransition, V>
{
    [[nodiscard]] auto binding() const noexcept { return member<&record_of<V>::binding>(*this); }

    [[nodiscard]] auto open() const noexcept { return member<&record_of<V>::open>(*this); }
};

namespace tyr::planning
{

/// Calls `f` with the view of the builder a transition is (its kind's: an ActionTransition, EndTransition,
/// TimedLiteralTransition or InitialTransition), for any reading of it (a label, or a successor's label as its view
/// reads it).
template<typename Reading, typename F>
decltype(auto) visit_transition(const Reading& transition, F f)
{
    return urd::visit_view(transition,
                           [&](const auto& view) -> decltype(auto)
                           { return std::visit([&](const auto& alternative) -> decltype(auto) { return urd::visit_view(alternative, f); }, view.variant()); });
}

}

/// A transition: the one of its kinds it is (a view of its record: std::visit reads it).
template<typename V>
struct urd::view_mixin<::tyr::planning::TransitionVariant, V>
{
    [[nodiscard]] auto variant() const noexcept { return member<&record_of<V>::variant>(*this); }

    /// The action binding it applies, starts or ends; none for timed initial literals and the initial transition.
    [[nodiscard]] auto binding() const
    {
        using Action = borrowed_view<::tyr::planning::ActionTransition, view_context_t<V>, builder<::tyr::planning::ActionTransition, view_context_t<V>>>;
        using Binding = decltype(std::declval<const Action&>().binding());
        return ::tyr::planning::visit_transition(static_cast<const V&>(*this),
                                                 [](const auto& transition) -> std::optional<Binding>
                                                 {
                                                     if constexpr (requires { transition.binding(); })
                                                         return transition.binding();
                                                     else
                                                         return std::nullopt;
                                                 });
    }

    static constexpr auto functions() noexcept { return urd::Functions<urd::function<"binding", &view_mixin::binding>> {}; }
};

#endif
