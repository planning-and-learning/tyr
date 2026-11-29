// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_LITERAL_DATA_HPP_
#define TYR_FORMALISM_LITERAL_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

template<::tyr::TaskKind T, ::tyr::formalism::FactKind F>
struct data<::tyr::formalism::Literal<T, F>>
{
    urd::key<::tyr::formalism::Literal<T, F>> index;
    urd::index<::tyr::formalism::Atom<T, F>> atom;
    bool polarity = false;

    data() = default;

    data(urd::index<::tyr::formalism::Atom<T, F>> atom_, bool polarity_) : index(), atom(atom_), polarity(polarity_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"atom", &data::atom>, urd::field<"polarity", &data::polarity>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Literal<T, F>> key() const noexcept { return urd::key<::tyr::formalism::Literal<T, F>>(index); }
};

}

#endif
