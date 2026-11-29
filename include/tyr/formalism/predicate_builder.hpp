// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PREDICATE_BUILDER_HPP_
#define TYR_FORMALISM_PREDICATE_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/predicate_data.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of Predicate: its record's members, each in its built form (urd::built_t).
template<::tyr::formalism::FactKind T, typename C>
struct builder<::tyr::formalism::Predicate<T>, C>
{
    urd::key<::tyr::formalism::Predicate<T>> index;
    urd::built_t<urd::flat_string, C> name;
    urd::built_t<ygg::uint_t, C> arity = 0;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"name", &builder::name>, urd::field<"arity", &builder::arity>> {}; }
};

}  // namespace urd

#endif
