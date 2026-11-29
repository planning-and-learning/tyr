// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_FUNCTION_TERM_VALUE_BUILDER_HPP_
#define TYR_FORMALISM_FUNCTION_TERM_VALUE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_builder.hpp"
#include "tyr/formalism/function_term_value_data.hpp"
#include "tyr/formalism/function_term_value_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of FunctionTermValue: its record's members, each in its built form (urd::built_t).
template<::tyr::formalism::FactKind F, typename C>
struct builder<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, F>, C>
{
    urd::key<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, F>> index;
    urd::built_t<urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, F>>, C> fterm;
    urd::built_t<ygg::float_t, C> value = 0.0;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"fterm", &builder::fterm>, urd::field<"value", &builder::value>> {}; }
};

}  // namespace urd

#endif
