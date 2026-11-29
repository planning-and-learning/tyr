// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_ATOM_STORAGE_BUILDER_HPP_
#define TYR_PLANNING_STATES_STORAGES_ATOM_STORAGE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/atom_storage_data.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A state's derived atoms being built: their bits (its record holds their words, state_data.hpp).
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::AtomStorage<Kind>, C>
{
    urd::key<::tyr::planning::AtomStorage<Kind>> index;
    urd::built_t<::tyr::planning::StateBitWords, C> indices;

    void set(urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>> atom) { indices.insert(static_cast<ygg::uint_t>(atom.value)); }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"indices", &builder::indices>> {}; }

    static constexpr auto functions() noexcept { return urd::Functions<urd::function<"set", &builder::set, urd::arg<"index">>> {}; }
};

}  // namespace urd

#endif
