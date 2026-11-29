// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_FUNCTION_TERM_VALUE_DATA_HPP_
#define TYR_FORMALISM_FUNCTION_TERM_VALUE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

template<::tyr::formalism::FactKind F>
struct data<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, F>>
{
    urd::key<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, F>> index;
    urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>> fterm;
    ygg::float_t value = 0.0;

    data() = default;

    data(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>> fterm_, ygg::float_t value_) : index(), fterm(fterm_), value(value_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"fterm", &data::fterm>, urd::field<"value", &data::value>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, F>> key() const noexcept
    { return urd::key<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, F>>(index); }
};

}

#endif
