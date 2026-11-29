// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_FDR_FACT_DATA_HPP_
#define TYR_FORMALISM_FDR_FACT_DATA_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"

#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

template<::tyr::formalism::FactKind T>
struct data<::tyr::formalism::FDRFact<T>>
{
    urd::index<::tyr::formalism::FDRVariable<T>> variable;
    ::tyr::formalism::FDRValue value;

    data() = default;

    data(urd::index<::tyr::formalism::FDRVariable<T>> variable_, ::tyr::formalism::FDRValue value_) : variable(variable_), value(value_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"variable", &data::variable>, urd::field<"value", &data::value>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

}

#endif
