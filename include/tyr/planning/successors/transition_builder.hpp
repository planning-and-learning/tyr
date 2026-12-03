// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_BUILDER_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_BUILDER_HPP_

#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/transition_data.hpp"

#include <cstdint>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view_decl.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of an action's transition: its binding (a row of the task's, or one built).
template<typename C>
struct builder<::tyr::planning::ActionTransition, C>
{
    urd::key<::tyr::planning::ActionTransition> index;
    urd::built_t<urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>, C> binding;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"binding", &builder::binding>> {}; }
};

/// The builder of an end's transition: its binding and its open action's position.
template<typename C>
struct builder<::tyr::planning::EndTransition, C>
{
    urd::key<::tyr::planning::EndTransition> index;
    urd::built_t<urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>, C> binding;
    urd::built_t<std::uint32_t, C> open;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"binding", &builder::binding>, urd::field<"open", &builder::open>> {}; }
};

/// The builder of the timed literals' transition: nothing of its own.
template<typename C>
struct builder<::tyr::planning::TimedLiteralTransition, C>
{
    urd::key<::tyr::planning::TimedLiteralTransition> index;

    static constexpr auto fields() noexcept { return urd::Fields<> {}; }
};

/// The builder of the initial transition: nothing of its own.
template<typename C>
struct builder<::tyr::planning::InitialTransition, C>
{
    urd::key<::tyr::planning::InitialTransition> index;

    static constexpr auto fields() noexcept { return urd::Fields<> {}; }
};

/// The builder of a transition: the one of its kinds it is (interned, or built).
template<typename C>
struct builder<::tyr::planning::TransitionVariant, C>
{
    urd::key<::tyr::planning::TransitionVariant> index;
    urd::built_t<::tyr::planning::TransitionIndexVariant, C> variant;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"variant", &builder::variant>> {}; }
};

}

namespace tyr::planning
{

/// Builds into `out` (a transition built through C, its records from `storage`) the transition of an action binding: the
/// key of an interned row, or a copy of a row being built (urd::build_from).
template<typename C, typename Storage, formalism::ActionRowViewConcept Binding>
void build_action_transition(urd::builder<TransitionVariant, C>& out, Storage& storage, Binding binding)
{
    auto& child = urd::builder_of<ActionTransition>(out.variant, storage).binding;
    if constexpr (urd::Indexed<Binding>)
        child = binding.index();
    else
        urd::build_from(binding, urd::builder_of(child, storage));
}

/// Builds into `out` the transition that ends the open action at position `open`, its binding `binding`.
template<typename C, typename Storage>
void build_end_transition(urd::builder<TransitionVariant, C>& out, Storage& storage, formalism::ActionRowView binding, std::uint32_t open)
{
    auto& end = urd::builder_of<EndTransition>(out.variant, storage);
    end.binding = binding.index();
    end.open = open;
}

/// Builds into `out` the transition of the next timed initial literals.
template<typename C, typename Storage>
void build_timed_literal_transition(urd::builder<TransitionVariant, C>& out, Storage& storage)
{ urd::builder_of<TimedLiteralTransition>(out.variant, storage); }

/// Builds into `out` the transition that draws the initial state.
template<typename C, typename Storage>
void build_initial_transition(urd::builder<TransitionVariant, C>& out, Storage& storage)
{ urd::builder_of<InitialTransition>(out.variant, storage); }

}

#endif
