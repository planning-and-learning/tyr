// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_FUNCTION_TERM_DATA_HPP_
#define TYR_FORMALISM_FUNCTION_TERM_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/formalism/declarations.hpp>

namespace urd
{

template<::tyr::formalism::FactKind F>
struct data<::tyr::formalism::FunctionTerm<::tyr::LiftedTag, F>>
{
    urd::key<::tyr::formalism::FunctionTerm<::tyr::LiftedTag, F>> index;
    urd::index<::tyr::formalism::Parameters> parameters;
    urd::index<::tyr::formalism::Function<F>> function;
    ::tyr::formalism::TermList terms;

    data() = default;

    data(urd::index<::tyr::formalism::Parameters> parameters_, urd::index<::tyr::formalism::Function<F>> function_, ::tyr::formalism::TermList terms_) :
        index(),
        parameters(parameters_),
        function(function_),
        terms(std::move(terms_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"parameters", &data::parameters>, urd::field<"function", &data::function>, urd::field<"terms", &data::terms>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::FunctionTerm<::tyr::LiftedTag, F>> key() const noexcept
    { return urd::key<::tyr::formalism::FunctionTerm<::tyr::LiftedTag, F>>(index); }
};

template<::tyr::formalism::FactKind F>
struct data<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>>
{
    urd::key<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>> index;
    urd::key<::tyr::formalism::Function<F>, ygg::Row<::tyr::formalism::Function<F>>> row;

    data() = default;

    data(urd::key<::tyr::formalism::Function<F>, ygg::Row<::tyr::formalism::Function<F>>> row_) : index(), row(row_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"row", &data::row>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>> key() const noexcept
    { return urd::key<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>>(index); }
};

}

#endif
