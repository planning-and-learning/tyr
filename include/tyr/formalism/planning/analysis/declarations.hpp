/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_FORMALISM_PLANNING_ANALYSIS_DECLARATIONS_HPP_
#define TYR_FORMALISM_PLANNING_ANALYSIS_DECLARATIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/analysis/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::analysis
{

/**
 * urd::index based internal representation of variable domains.
 */

using AxiomDomainMap = ScopedDomainMap<formalism::Axiom<LiftedTag>>;

using ConjunctiveConditionDomain = SimpleScopedDomain<formalism::ConjunctiveCondition<LiftedTag>>;

using ConjunctiveEffectDomain = SimpleScopedDomain<formalism::ConjunctiveEffect<LiftedTag>>;

/// Defined in variable_domains.hpp, so that the sources including this header complete none of their maps.
struct ConditionalEffectDomainData;
struct ActionDomainData;
struct TaskVariableDomains;

using ConditionalEffectDomain = Scoped<formalism::ConditionalEffect<LiftedTag>, ConditionalEffectDomainData>;

using ConditionalEffectDomainMap = urd::Store<urd::map<urd::index<formalism::ConditionalEffect<LiftedTag>>, ConditionalEffectDomain>>;

using ActionDomain = Scoped<formalism::Action<LiftedTag>, ActionDomainData>;

using ActionDomainMap = urd::Store<urd::map<urd::index<formalism::Action<LiftedTag>>, ActionDomain>>;

/**
 * View based external representation of variable domains.
 */

template<typename C>
using AxiomDomainViewMap = ScopedDomainViewMap<formalism::Axiom<LiftedTag>, C>;

template<typename C>
using ConjunctiveConditionDomainView = SimpleScopedDomainView<formalism::ConjunctiveCondition<LiftedTag>, C>;

template<typename C>
using ConjunctiveEffectDomainView = SimpleScopedDomainView<formalism::ConjunctiveEffect<LiftedTag>, C>;

template<typename C>
struct ConditionalEffectDomainViewData
{
    ConjunctiveConditionDomainView<C> condition_domain;
    ConjunctiveEffectDomainView<C> effect_domain;

    static constexpr std::string_view name = "ConditionalEffectDomainViewData";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"condition_domain", &ConditionalEffectDomainViewData::condition_domain>,
                           urd::field<"effect_domain", &ConditionalEffectDomainViewData::effect_domain>> {};
    }
};

template<typename C>
using ConditionalEffectDomainView = ScopedView<formalism::ConditionalEffect<LiftedTag>, ConditionalEffectDomainViewData<C>, C>;

template<typename C>
using ConditionalEffectDomainViewMap = urd::Store<urd::map<urd::index_view<formalism::ConditionalEffect<LiftedTag>, C>, ConditionalEffectDomainView<C>>>;

template<typename C>
struct ActionDomainViewData
{
    ConjunctiveConditionDomainView<C> precondition_domain;
    ConditionalEffectDomainViewMap<C> effect_domains;

    static constexpr std::string_view name = "ActionDomainViewData";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"precondition_domain", &ActionDomainViewData::precondition_domain>,
                           urd::field<"effect_domains", &ActionDomainViewData::effect_domains>> {};
    }
};

template<typename C>
using ActionDomainView = ScopedView<formalism::Action<LiftedTag>, ActionDomainViewData<C>, C>;

template<typename C>
using ActionDomainViewMap = urd::Store<urd::map<urd::index_view<formalism::Action<LiftedTag>, C>, ActionDomainView<C>>>;

}

#endif
