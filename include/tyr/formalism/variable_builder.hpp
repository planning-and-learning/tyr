// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_VARIABLE_BUILDER_HPP_
#define TYR_FORMALISM_VARIABLE_BUILDER_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/variable_data.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of Variable: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::Variable, C>
{
    urd::key<::tyr::formalism::Variable> index;
    urd::built_t<urd::flat_string, C> name;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"name", &builder::name>> {}; }
};

}  // namespace urd

#endif
