// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_FDR_VARIABLE_DATA_HPP_
#define TYR_FORMALISM_PLANNING_FDR_VARIABLE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <utility>

namespace urd
{

template<::tyr::formalism::FactKind T>
struct data<::tyr::formalism::FDRVariable<T>>
{
    urd::key<::tyr::formalism::FDRVariable<T>> index;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, T>>>, urd::flat> atoms;

    data() = default;

    data(urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, T>>>, urd::flat> atoms_) : index(), atoms(std::move(atoms_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"atoms", &data::atoms>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::FDRVariable<T>> key() const noexcept { return urd::key<::tyr::formalism::FDRVariable<T>>(index); }
};

}

#endif
