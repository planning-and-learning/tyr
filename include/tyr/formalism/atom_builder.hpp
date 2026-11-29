// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_ATOM_BUILDER_HPP_
#define TYR_FORMALISM_ATOM_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_data.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/parameters_builder.hpp"
#include "tyr/formalism/predicate_builder.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_builder.hpp>

namespace urd
{

/// The builder of Atom: its record's members, each in its built form (urd::built_t).
template<::tyr::formalism::FactKind F, typename C>
struct builder<::tyr::formalism::Atom<::tyr::LiftedTag, F>, C>
{
    urd::key<::tyr::formalism::Atom<::tyr::LiftedTag, F>> index;
    urd::built_t<urd::index<::tyr::formalism::Parameters>, C> parameters;
    urd::built_t<urd::index<::tyr::formalism::Predicate<F>>, C> predicate;
    urd::built_t<::tyr::formalism::TermList, C> terms;

    static constexpr auto fields() noexcept
    {
        return urd::
            Fields<urd::field<"parameters", &builder::parameters>, urd::field<"predicate", &builder::predicate>, urd::field<"terms", &builder::terms>> {};
    }
};

/// The builder of Atom: its record's members, each in its built form (urd::built_t).
template<::tyr::formalism::FactKind F, typename C>
struct builder<::tyr::formalism::Atom<::tyr::GroundTag, F>, C>
{
    urd::key<::tyr::formalism::Atom<::tyr::GroundTag, F>> index;
    urd::built_t<urd::key<::tyr::formalism::Predicate<F>, ygg::Row<::tyr::formalism::Predicate<F>>>, C> row;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"row", &builder::row>> {}; }
};

}  // namespace urd

#endif
