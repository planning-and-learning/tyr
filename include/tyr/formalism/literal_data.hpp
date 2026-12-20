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
    urd::index<::tyr::formalism::Atom<T, F>> atom;
    bool polarity = false;

    data() = default;

    data(urd::index<::tyr::formalism::Atom<T, F>> atom_, bool polarity_) : atom(atom_), polarity(polarity_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    using fields = urd::Fields<urd::field<"atom", &data::atom>, urd::field<"polarity", &data::polarity>>;
};

}

#endif
