// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_MONITOR_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_MONITOR_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/monitor_data.hpp"
#include "tyr/formalism/planning/monitor_view.hpp"

#include <cstdint>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of Monitor: its record's members, each in its built form (urd::built_t).
template<::tyr::TaskKind T, typename C>
struct builder<::tyr::formalism::Monitor<T>, C>
{
    urd::key<::tyr::formalism::Monitor<T>> index;
    urd::built_t<ygg::uint_t, C> width;
    urd::built_t<urd::flat_vector<std::uint8_t>, C> universal;
    urd::built_t<urd::flat_optional<urd::index<::tyr::formalism::Preference>>, C> preference;
    urd::built_t<ygg::uint_t, C> depth;
    urd::built_t<ygg::uint_t, C> multiplicity;
    urd::built_t<::tyr::formalism::Constraint<T>, C> formula;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"width", &builder::width>,
                           urd::field<"universal", &builder::universal>,
                           urd::field<"preference", &builder::preference>,
                           urd::field<"depth", &builder::depth>,
                           urd::field<"multiplicity", &builder::multiplicity>,
                           urd::field<"formula", &builder::formula>> {};
    }
};

}  // namespace urd

#endif
