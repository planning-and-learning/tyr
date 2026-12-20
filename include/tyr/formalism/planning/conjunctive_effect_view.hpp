// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_CONJUNCTIVE_EFFECT_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_CONJUNCTIVE_EFFECT_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"

#include <concepts>
#include <fmt/base.h>
#include <ranges>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, typename V>
struct view_mixin<::tyr::formalism::ConjunctiveEffect<T>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto literals() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return self().template member<&urd::record_of<V>::literals>().elements(); }

    auto add_facts() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::add_facts>().elements(); }

    auto del_facts() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::del_facts>().elements(); }

    auto numeric_effects() const noexcept { return self().template member<&urd::record_of<V>::numeric_effects>().elements(); }

    auto total_cost_effect() const noexcept { return self().template member<&urd::record_of<V>::total_cost_effect>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::PolarityKind F>
    auto facts() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return self().template member<::tyr::formalism::effect_facts_of<urd::record_of<V>, F>>().elements(); }

    /// The atoms it adds (`polarity`) or deletes, borrowing the repository.
    auto atoms(bool polarity) const
    {
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
        {
            auto facts = polarity ? self().template facts<::tyr::formalism::PositiveTag>() : self().template facts<::tyr::formalism::NegativeTag>();
            return std::move(facts) | std::views::filter([](auto fact) { return fact.has_value(); })
                   | std::views::transform([](auto fact) { return *fact.atom(); });
        }
        else
        {
            return literals() | std::views::filter([polarity](auto literal) { return literal.polarity() == polarity; })
                   | std::views::transform([](auto literal) { return literal.atom(); });
        }
    }

    static constexpr auto functions() noexcept { return urd::Functions<urd::function<"atoms", &view_mixin::atoms, urd::arg<"polarity">>> {}; }
};
}  // namespace urd

/// An effect: (and literals... numeric effects...), a ground one's added and deleted facts as literals.
template<tyr::TaskKind T>
struct fmt::formatter<urd::index_view<tyr::formalism::ConjunctiveEffect<T>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::ConjunctiveEffect<T>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
