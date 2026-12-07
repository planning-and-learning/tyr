// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_FUNCTION_TERM_BUILDER_HPP_
#define TYR_FORMALISM_FUNCTION_TERM_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/function_builder.hpp"
#include "tyr/formalism/function_term_data.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/parameters_builder.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of FunctionTerm: its record's members, each the counterpart of its record's.
template<::tyr::formalism::FactKind F, typename C>
struct builder<::tyr::formalism::FunctionTerm<::tyr::LiftedTag, F>, C>
{
    urd::key<::tyr::formalism::FunctionTerm<::tyr::LiftedTag, F>> index;
    urd::child<::tyr::formalism::Parameters, C> parameters;
    urd::child<::tyr::formalism::Function<F>, C> function;
    urd::Store<urd::sequence<std::variant<urd::child<::tyr::formalism::Object, C>, ::tyr::formalism::ParameterPosition>>> terms;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"parameters", &builder::parameters>, urd::field<"function", &builder::function>, urd::field<"terms", &builder::terms>> {}; }
};

/// The builder of FunctionTerm: its record's members, each the counterpart of its record's.
template<::tyr::formalism::FactKind F, typename C>
struct builder<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>, C>
{
    urd::key<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>> index;
    urd::child<ygg::Row<::tyr::formalism::Function<F>>, C> row;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"row", &builder::row>> {}; }
};

}  // namespace urd

#endif
