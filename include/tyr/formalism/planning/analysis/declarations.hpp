// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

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
/// The domains of the variables that quantifiers bind in formulas over the state trajectory (constraints, preferences),
/// by variable: a variable names its binder (loki uniquifies them: TranslatorOptions::uniquify_constraint_variables).
using ConstraintDomainMap = urd::Store<urd::map<urd::index<formalism::Variable>, VariableDomain>>;

struct ConditionalEffectDomainData;
struct ActionDomainData;
struct TaskVariableDomains;

using ConditionalEffectDomain = Scoped<formalism::ConditionalEffect<LiftedTag>, ConditionalEffectDomainData>;

using ConditionalEffectDomainMap = urd::Store<urd::map<urd::index<formalism::ConditionalEffect<LiftedTag>>, ConditionalEffectDomain>>;

using ActionDomain = Scoped<formalism::ActionVariant<LiftedTag>, ActionDomainData>;

using ActionDomainMap = urd::Store<urd::map<urd::index<formalism::ActionVariant<LiftedTag>>, ActionDomain>>;

/**
 * View based external representation of variable domains.
 */

template<typename C>
using AxiomDomainViewMap = ScopedDomainViewMap<formalism::Axiom<LiftedTag>, C>;

template<typename C>
using ConstraintDomainViewMap = urd::Store<urd::map<urd::index_view<formalism::Variable, C>, VariableDomainView<C>>>;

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
    ConstraintDomainViewMap<C> preference_domains;

    static constexpr std::string_view name = "ActionDomainViewData";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"precondition_domain", &ActionDomainViewData::precondition_domain>,
                           urd::field<"effect_domains", &ActionDomainViewData::effect_domains>,
                           urd::field<"preference_domains", &ActionDomainViewData::preference_domains>> {};
    }
};

template<typename C>
using ActionDomainView = ScopedView<formalism::ActionVariant<LiftedTag>, ActionDomainViewData<C>, C>;

template<typename C>
using ActionDomainViewMap = urd::Store<urd::map<urd::index_view<formalism::ActionVariant<LiftedTag>, C>, ActionDomainView<C>>>;

}

#endif
