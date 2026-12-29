// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_EXTENDED_STATE_BUILDER_HPP_
#define TYR_PLANNING_STATES_EXTENDED_STATE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/atom_storage_builder.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"

#include <optional>
#include <urd/elements/children.hpp>
#include <urd/elements/pack.hpp>

namespace urd
{

/// An extended state (a builder only: stored nowhere): the state it extends, shared, not copied (valid as long as the
/// view given to AxiomEvaluator::extend is), and its derived atoms, a builder of the state's repository's pool. Held by
/// value: in a pool, it would keep the state it shares, and with it the pool's own repository.
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::ExtendedState<Kind>, C>
{
    /// None in an empty builder only.
    std::optional<urd::shared_view<::tyr::planning::UnextendedState<Kind>, C, builder<::tyr::planning::UnextendedState<Kind>, C>>> unextended;
    urd::child<::tyr::planning::AtomStorage<Kind>, C> atom_storage;

    using fields = urd::Fields<urd::field<"unextended", &builder::unextended>, urd::field<"atom_storage", &builder::atom_storage>>;
};

}  // namespace urd

#endif
