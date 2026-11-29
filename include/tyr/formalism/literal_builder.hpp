// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_LITERAL_BUILDER_HPP_
#define TYR_FORMALISM_LITERAL_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_data.hpp"
#include "tyr/formalism/literal_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of Literal: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, ::tyr::formalism::FactKind F, typename C>
struct builder<::tyr::formalism::Literal<T, F>, C>
{
    urd::key<::tyr::formalism::Literal<T, F>> index;
    urd::built_t<urd::index<::tyr::formalism::Atom<T, F>>, C> atom;
    urd::built_t<bool, C> polarity = false;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"atom", &builder::atom>, urd::field<"polarity", &builder::polarity>> {}; }
};

}  // namespace urd

#endif
