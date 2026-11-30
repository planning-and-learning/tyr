// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PREFERENCE_BUILDER_HPP_
#define TYR_FORMALISM_PREFERENCE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/preference_data.hpp"
#include "tyr/formalism/preference_view.hpp"

#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// The builder of Preference: its record's members, each in its built form (urd::built_t).
template<typename C>
struct builder<::tyr::formalism::Preference, C>
{
    urd::key<::tyr::formalism::Preference> index;
    urd::built_t<urd::flat_string, C> name;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"name", &builder::name>> {}; }
};

}  // namespace urd

#endif
