// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_data.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/formatter.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <concepts>
#include <fmt/base.h>
#include <ranges>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formalism/values.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::EnvironmentTag E, typename V>
struct view_mixin<::tyr::formalism::Action<T, E>, V>
{
    const auto& name() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return member<&record_of<V>::name>(*this); }

    const auto& original_name() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return member<&record_of<V>::original_name>(*this); }

    auto original_arity() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return member<&record_of<V>::original_arity>(*this); }

    auto variables() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return member<&record_of<V>::variables>(*this); }

    auto row() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return member<&record_of<V>::row>(*this); }

    auto condition() const noexcept { return member<&record_of<V>::condition>(*this); }

    auto effects() const noexcept { return member<&record_of<V>::effects>(*this); }

    /// Its choices of nature: OneOfEffect, ProbabilisticEffect, or (general) a ChoiceVariant of either.
    auto choices() const noexcept
        requires ::tyr::NatureEnvironment<E>
    { return member<&record_of<V>::choices>(*this); }

    auto arity() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return variables().size(); }

    auto action() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return row().relation(); }

    static constexpr auto functions() noexcept
    {
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
            return urd::Functions<urd::function<"action", &view_mixin::action>> {};
        else
            return urd::Functions<urd::function<"arity", &view_mixin::arity>> {};
    }
};
}  // namespace urd

/// An action: (:action name :parameters (...) :precondition C :effect E); a ground one is named after its binding.
template<tyr::TaskKind T, tyr::EnvironmentTag E>
struct fmt::formatter<urd::index_view<tyr::formalism::Action<T, E>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Action<T, E>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
