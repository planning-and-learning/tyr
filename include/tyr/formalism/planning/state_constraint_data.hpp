// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_STATE_CONSTRAINT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_STATE_CONSTRAINT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <type_traits>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A state formula of a formula over the state trajectory: the derived atom whose axioms define its goal description (over
/// the variables of the quantifiers above it, by their position: outermost first).
template<>
struct data<::tyr::formalism::StateConstraint>
{
    urd::key<::tyr::formalism::StateConstraint> index;
    urd::index<::tyr::formalism::Atom<::tyr::LiftedTag, ::tyr::formalism::DerivedTag>> atom;

    data() = default;

    explicit data(urd::index<::tyr::formalism::Atom<::tyr::LiftedTag, ::tyr::formalism::DerivedTag>> atom_) : index(), atom(atom_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"atom", &data::atom>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::StateConstraint> key() const noexcept { return urd::key<::tyr::formalism::StateConstraint>(index); }
};

}  // namespace urd

#endif
