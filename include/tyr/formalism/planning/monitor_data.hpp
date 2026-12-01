// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_MONITOR_DATA_HPP_
#define TYR_FORMALISM_PLANNING_MONITOR_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <cstdint>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A monitor of a task's formulas over the state trajectory (monitors/compilation.hpp): one conjunct of them (hard), or
/// one occurrence of a preference (soft), its formula `formula` under its quantifier prefix (`universal`: whether each of
/// its slots is universal; a ground monitor's is empty) after `width` free variables (an action's parameters for its
/// precondition preferences, bound where it applies; none for the task's formulas), the preference it is an occurrence of (none: hard), the slots
/// outside that preference (`depth`: a violation per binding of them), and how many occurrences it stands for
/// (`multiplicity`: the objects of the preference's slots its formula reads nowhere, one factor each, and the equal
/// occurrences of a ground task).
template<::tyr::TaskKind T>
struct data<::tyr::formalism::Monitor<T>>
{
    urd::key<::tyr::formalism::Monitor<T>> index;
    ygg::uint_t width = 0;
    urd::flat_vector<std::uint8_t> universal;
    urd::flat_optional<urd::index<::tyr::formalism::Preference>> preference;
    ygg::uint_t depth = 0;
    ygg::uint_t multiplicity = 1;
    ::tyr::formalism::Constraint<T> formula;

    data() = default;

    data(ygg::uint_t width_,
         urd::flat_vector<std::uint8_t> universal_,
         urd::flat_optional<urd::index<::tyr::formalism::Preference>> preference_,
         ygg::uint_t depth_,
         ygg::uint_t multiplicity_,
         ::tyr::formalism::Constraint<T> formula_) :
        index(),
        width(width_),
        universal(std::move(universal_)),
        preference(std::move(preference_)),
        depth(depth_),
        multiplicity(multiplicity_),
        formula(std::move(formula_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"width", &data::width>,
                           urd::field<"universal", &data::universal>,
                           urd::field<"preference", &data::preference>,
                           urd::field<"depth", &data::depth>,
                           urd::field<"multiplicity", &data::multiplicity>,
                           urd::field<"formula", &data::formula>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Monitor<T>> key() const noexcept { return urd::key<::tyr::formalism::Monitor<T>>(index); }
};

}  // namespace urd

#endif
