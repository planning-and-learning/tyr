// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_LITERAL_BUILDER_HPP_
#define TYR_FORMALISM_LITERAL_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_data.hpp"
#include "tyr/formalism/literal_view.hpp"

#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of Literal: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, ::tyr::formalism::FactKind F, typename C>
struct builder<::tyr::formalism::Literal<T, F>, C>
{
    urd::key<::tyr::formalism::Literal<T, F>> index;
    urd::child<::tyr::formalism::Atom<T, F>, C> atom;
    bool polarity = false;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"atom", &builder::atom>, urd::field<"polarity", &builder::polarity>> {}; }
};

}  // namespace urd

#endif
