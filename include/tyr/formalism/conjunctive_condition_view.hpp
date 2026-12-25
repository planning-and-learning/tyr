// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_CONJUNCTIVE_CONDITION_VIEW_HPP_
#define TYR_FORMALISM_CONJUNCTIVE_CONDITION_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_data.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <concepts>
#include <fmt/base.h>
#include <functional>
#include <ranges>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <utility>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::formalism::detail
{
/// A predicate of kind F through the repository a view V reads through (urd::view_context_t: of any view, a child
/// view too).
template<typename V, typename F>
using PredicateViewOf = urd::index_view<Predicate<F>, urd::view_context_t<V>>;
}  // namespace tyr::formalism::detail

namespace urd
{
/// The view of a conjunctive condition through either repository: the lifted condition is stored by both, the ground
/// one by planning's.
template<::tyr::TaskKind T, typename V>
struct view_mixin<::tyr::formalism::ConjunctiveCondition<T>, V>
{
    auto variables() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return member<&record_of<V>::variables>(*this); }

    auto static_literals() const noexcept { return member<&record_of<V>::static_literals>(*this).elements(); }

    auto fluent_literals() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return member<&record_of<V>::fluent_literals>(*this).elements(); }

    auto derived_literals() const noexcept { return member<&record_of<V>::derived_literals>(*this).elements(); }

    auto positive_facts() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return member<&record_of<V>::positive_facts>(*this).elements(); }

    auto negative_facts() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return member<&record_of<V>::negative_facts>(*this).elements(); }

    auto numeric_constraints() const noexcept(std::same_as<T, ::tyr::GroundTag>) { return member<&record_of<V>::numeric_constraints>(*this).elements(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind F>
    auto literals(F /*kind*/) const noexcept
    { return member<::tyr::formalism::condition_literals_of<record_of<V>, F, T>>(*this).elements(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::PolarityKind F>
    auto facts(F /*kind*/) const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return member<::tyr::formalism::condition_facts_of<record_of<V>, F>>(*this).elements(); }

    auto arity() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return variables().size(); }

    /// Whether the condition has no literals, facts and numeric constraints, i.e., holds in every state.
    [[nodiscard]] bool empty() const
    {
        const auto empty =
            literals(::tyr::formalism::StaticTag {}).empty() && literals(::tyr::formalism::DerivedTag {}).empty() && numeric_constraints().empty();
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
            return empty && facts(::tyr::formalism::PositiveTag {}).empty() && facts(::tyr::formalism::NegativeTag {}).empty();
        else
            return empty && literals(::tyr::formalism::FluentTag {}).empty();
    }

    /// Projects represented atoms of the requested polarity, borrowing the repository.
    template<::tyr::formalism::FactKind F>
    auto atoms(F /*kind*/, bool polarity) const
    {
        if constexpr (std::same_as<T, ::tyr::GroundTag> && std::same_as<F, ::tyr::formalism::FluentTag>)
        {
            auto facts = polarity ? this->facts(::tyr::formalism::PositiveTag {}) : this->facts(::tyr::formalism::NegativeTag {});
            return std::move(facts) | std::views::filter([](auto fact) { return fact.has_value(); })
                   | std::views::transform([](auto fact) { return *fact.atom(); });
        }
        else
        {
            return literals(F {}) | std::views::filter([polarity](auto literal) { return literal.polarity() == polarity; })
                   | std::views::transform([](auto literal) { return literal.atom(); });
        }
    }

    template<::tyr::formalism::FactKind F>
    auto atoms(bool polarity, ::tyr::formalism::detail::PredicateViewOf<V, F> predicate) const
    {
        return atoms(F {}, polarity) | std::views::filter([predicate](auto atom) { return atom.predicate() == predicate; });
    }

    static constexpr auto functions() noexcept
    {
        using Self = const view_mixin&;
        const auto atoms = urd::Functions<
            urd::function<"atoms",
                          static_cast<decltype(std::declval<Self>()
                                                   .atoms(true, std::declval<::tyr::formalism::detail::PredicateViewOf<V, ::tyr::formalism::StaticTag>>())) (
                              view_mixin::*)(bool, ::tyr::formalism::detail::PredicateViewOf<V, ::tyr::formalism::StaticTag>) const>(
                              &view_mixin::template atoms<::tyr::formalism::StaticTag>),
                          urd::arg<"polarity">,
                          urd::arg<"predicate">>,
            urd::function<"atoms",
                          static_cast<decltype(std::declval<Self>()
                                                   .atoms(true, std::declval<::tyr::formalism::detail::PredicateViewOf<V, ::tyr::formalism::FluentTag>>())) (
                              view_mixin::*)(bool, ::tyr::formalism::detail::PredicateViewOf<V, ::tyr::formalism::FluentTag>) const>(
                              &view_mixin::template atoms<::tyr::formalism::FluentTag>),
                          urd::arg<"polarity">,
                          urd::arg<"predicate">>,
            urd::function<"atoms",
                          static_cast<decltype(std::declval<Self>()
                                                   .atoms(true, std::declval<::tyr::formalism::detail::PredicateViewOf<V, ::tyr::formalism::DerivedTag>>())) (
                              view_mixin::*)(bool, ::tyr::formalism::detail::PredicateViewOf<V, ::tyr::formalism::DerivedTag>) const>(
                              &view_mixin::template atoms<::tyr::formalism::DerivedTag>),
                          urd::arg<"polarity">,
                          urd::arg<"predicate">>> {};
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
            return atoms + urd::Functions<urd::function<"empty", &view_mixin::empty>> {};
        else
            return atoms + urd::Functions<urd::function<"arity", &view_mixin::arity>, urd::function<"empty", &view_mixin::empty>> {};
    }
};
}  // namespace urd

namespace tyr::formalism
{
/// Calls the callback with each static, fluent and derived literal.
template<typename C, typename Callback>
void for_each_literal(urd::index_view<ConjunctiveCondition<LiftedTag>, C> condition, Callback callback)
{
    std::ranges::for_each(condition.literals(StaticTag {}), std::ref(callback));
    std::ranges::for_each(condition.literals(FluentTag {}), std::ref(callback));
    std::ranges::for_each(condition.literals(DerivedTag {}), std::ref(callback));
}
}  // namespace tyr::formalism

/// A condition: (and literals... constraints...), a ground one's facts as the literals they stand for.
template<tyr::TaskKind T>
struct fmt::formatter<urd::index_view<tyr::formalism::ConjunctiveCondition<T>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::ConjunctiveCondition<T>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
