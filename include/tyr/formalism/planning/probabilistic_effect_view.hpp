// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_PROBABILISTIC_EFFECT_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_PROBABILISTIC_EFFECT_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/formatter.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <concepts>
#include <fmt/base.h>
#include <urd/elements/concepts.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::ChanceEnvironment E, typename V>
struct view_mixin<::tyr::formalism::ProbabilisticEffect<T, E>, V>
{
    auto variables() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return member<&record_of<V>::variables>(*this); }

    auto condition() const noexcept { return member<&record_of<V>::condition>(*this); }

    auto outcomes() const noexcept { return member<&record_of<V>::outcomes>(*this); }

    auto probabilities() const noexcept { return member<&record_of<V>::probabilities>(*this); }

    auto arity() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return variables().size(); }

    static constexpr auto functions() noexcept
    {
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
            return urd::Functions<> {};
        else
            return urd::Functions<urd::function<"arity", &view_mixin::arity>> {};
    }
};
}  // namespace urd

/// A probabilistic effect: (forall (variables) (when condition (probabilistic p outcome...))), without the forall or the when
/// it does not need.
template<tyr::TaskKind T, tyr::ChanceEnvironment E>
struct fmt::formatter<urd::index_view<tyr::formalism::ProbabilisticEffect<T, E>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::ProbabilisticEffect<T, E>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
