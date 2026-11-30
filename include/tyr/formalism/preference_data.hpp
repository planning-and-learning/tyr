// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PREFERENCE_DATA_HPP_
#define TYR_FORMALISM_PREFERENCE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{

/// A named preference (PDDL 3): its name, empty for an anonymous one. Each occurrence of a preference (a precondition's,
/// the goal's, a constraint's: a PreferenceConstraint) names it; (is-violated name) counts their violations.
template<>
struct data<::tyr::formalism::Preference>
{
    urd::key<::tyr::formalism::Preference> index;
    urd::flat_string name;

    data() = default;

    explicit data(urd::flat_string name_) : index(), name(std::move(name_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"name", &data::name>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Preference> key() const noexcept { return urd::key<::tyr::formalism::Preference>(index); }
};

}  // namespace urd

#endif
