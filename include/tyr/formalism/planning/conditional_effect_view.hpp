// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_CONDITIONAL_EFFECT_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_CONDITIONAL_EFFECT_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <concepts>
#include <fmt/base.h>
#include <span>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, typename V>
struct view_mixin<::tyr::formalism::ConditionalEffect<T>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    /// The variables it binds beyond its action's: none for a ground one.
    auto variables() const noexcept
    {
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
            return std::span<const ::tyr::formalism::VariableView> {};
        else
            return self().template member<&urd::record_of<V>::variables>();
    }

    auto condition() const noexcept { return self().template member<&urd::record_of<V>::condition>(); }

    auto effect() const noexcept { return self().template member<&urd::record_of<V>::effect>(); }

    auto arity() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return variables().size(); }

    /// Whether it fires wherever its action applies: it has no variables of its own and no condition.
    [[nodiscard]] bool is_unconditional() const { return variables().empty() && condition().empty(); }

    static constexpr auto functions() noexcept
    {
        // A ground builder's condition is stored or built, and the facts of the two do not unify: only a stored one answers.
        if constexpr (std::same_as<T, ::tyr::GroundTag> && !urd::Indexed<V>)
            return urd::Functions<urd::function<"variables", &view_mixin::variables>> {};
        else if constexpr (std::same_as<T, ::tyr::GroundTag>)
            return urd::Functions<urd::function<"variables", &view_mixin::variables>, urd::function<"is_unconditional", &view_mixin::is_unconditional>> {};
        else
            return urd::Functions<urd::function<"arity", &view_mixin::arity>, urd::function<"is_unconditional", &view_mixin::is_unconditional>> {};
    }
};
}  // namespace urd

/// A conditional effect: (forall (variables) (when condition effect)), without the forall or the when it does not need.
template<tyr::TaskKind T>
struct fmt::formatter<urd::index_view<tyr::formalism::ConditionalEffect<T>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::ConditionalEffect<T>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
