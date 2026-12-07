// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_VIEW_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_VIEW_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include <concepts>
#include <stdexcept>
#include <urd/elements/child.hpp>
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

/// The action binding of a transition (any reading of one: a label, or a successor's label as its view reads it; an
/// action applied or started), a row of the task's repository, which the transition's state repository nests: an
/// interned one as it is, a built one interned through `builder`. std::invalid_argument for a transition without one (an
/// end, timed initial literals, the initial one).
template<typename Reading>
formalism::ActionRowView binding_of(const Reading& transition, formalism::Builder& builder)
{
    const auto& repository = transition.context();
    return visit_transition(transition,
                            [&]<typename V>(const V& alternative) -> formalism::ActionRowView
                            {
                                if constexpr (std::same_as<typename urd::view_kind<V>::type, ActionTransition>)
                                {
                                    return urd::visit_view(alternative.binding(),
                                                           [&]<typename R>(const R& row) -> formalism::ActionRowView
                                                           {
                                                               if constexpr (urd::Indexed<R>)
                                                                   return urd::resolve(row.index(), *repository.task()->repository());
                                                               else
                                                                   return repository.task()->repository()->insert(row, builder).first;
                                                           });
                                }
                                else
                                {
                                    throw std::invalid_argument(
                                        "binding_of: the transition has no action binding (an end, timed initial literals, or the initial one).");
                                }
                            });
}

}

#endif
