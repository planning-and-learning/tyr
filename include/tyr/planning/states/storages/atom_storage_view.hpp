// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_ATOM_STORAGE_VIEW_HPP_
#define TYR_PLANNING_STATES_STORAGES_ATOM_STORAGE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <cassert>
#include <climits>
#include <cmath>
#include <cstddef>
#include <limits>
#include <ranges>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

/// A state's derived atoms (a view of their builder, read through the formalism repository): their bits.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::AtomStorage<Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] decltype(auto) indices() const noexcept { return self().template member<&urd::record_of<V>::indices>(); }

    [[nodiscard]] bool test(urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>> index) const
    { return indices().contains(static_cast<ygg::uint_t>(index.value)); }

    /// Its derived atoms, by their bits.
    [[nodiscard]] auto atoms() const noexcept
        requires urd::Builder<urd::record_of<V>>
    {
        return urd::transform(indices(),
                              [](ygg::uint_t i) { return urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>> { i }; });
    }

    static constexpr auto functions() noexcept
    {
        constexpr auto read = urd::Functions<urd::function<"test", &view_mixin::test, urd::arg<"index">>> {};
        // atoms(), where it has them (a builder's view).
        if constexpr (urd::Builder<urd::record_of<V>>)
            return read + urd::Functions<urd::function<"atoms", &view_mixin::atoms>> {};
        else
            return read;
    }
};

#endif
