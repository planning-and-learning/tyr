// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INVARIANT_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_INVARIANT_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/invariant_data.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <yggdrasil/core/config.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of Invariant: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::Invariant, C>
{
    urd::key<::tyr::formalism::Invariant> index;
    ygg::uint_t num_rigid_variables {};
    ygg::uint_t num_counted_variables {};
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::LiftedTag, ::tyr::formalism::FluentTag>, C>>> atoms;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"num_rigid_variables", &builder::num_rigid_variables>,
                           urd::field<"num_counted_variables", &builder::num_counted_variables>,
                           urd::field<"atoms", &builder::atoms>> {};
    }
};

}  // namespace urd

#endif
