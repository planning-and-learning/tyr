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

/// A state formula of a formula over the state trajectory: a conjunctive condition, read at one time, over the variables
/// of the quantifiers above it (by their position: outermost first; an action's parameters first in its preferences), as
/// an action's precondition is over its parameters. A ground one's fluent part is FDR facts.
template<::tyr::TaskKind T>
struct data<::tyr::formalism::StateConstraint<T>>
{
    urd::key<::tyr::formalism::StateConstraint<T>> index;
    urd::index<::tyr::formalism::ConjunctiveCondition<T>> condition;

    data() = default;

    explicit data(urd::index<::tyr::formalism::ConjunctiveCondition<T>> condition_) : index(), condition(condition_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"condition", &data::condition>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::StateConstraint<T>> key() const noexcept { return urd::key<::tyr::formalism::StateConstraint<T>>(index); }
};

}  // namespace urd

#endif
