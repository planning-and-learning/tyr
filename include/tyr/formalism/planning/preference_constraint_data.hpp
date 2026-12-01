// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_PREFERENCE_CONSTRAINT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_PREFERENCE_CONSTRAINT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// An occurrence of a named preference (PDDL 3) over its formula over the state trajectory.
template<::tyr::TaskKind T>
struct data<::tyr::formalism::PreferenceConstraint<T>>
{
    urd::key<::tyr::formalism::PreferenceConstraint<T>> index;
    urd::index<::tyr::formalism::Preference> preference;
    ::tyr::formalism::Constraint<T> operand;

    data() = default;

    data(urd::index<::tyr::formalism::Preference> preference_, ::tyr::formalism::Constraint<T> operand_) :
        index(),
        preference(preference_),
        operand(std::move(operand_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"preference", &data::preference>, urd::field<"operand", &data::operand>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::PreferenceConstraint<T>> key() const noexcept { return urd::key<::tyr::formalism::PreferenceConstraint<T>>(index); }
};

}  // namespace urd

#endif
