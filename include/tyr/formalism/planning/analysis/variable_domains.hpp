// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ANALYSIS_VARIABLE_DOMAINS_HPP_
#define TYR_FORMALISM_PLANNING_ANALYSIS_VARIABLE_DOMAINS_HPP_

#include "tyr/formalism/analysis/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/analysis/declarations.hpp"

#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>

namespace tyr::formalism::analysis
{

struct ConditionalEffectDomainData
{
    ConjunctiveConditionDomain condition_domain;
    ConjunctiveEffectDomain effect_domain;

    static constexpr std::string_view name = "ConditionalEffectDomainData";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"condition_domain", &ConditionalEffectDomainData::condition_domain>,
                           urd::field<"effect_domain", &ConditionalEffectDomainData::effect_domain>> {};
    }
};

/// An action's domains: its precondition's, its conditional effects', and those of the variables its precondition
/// preferences quantify (a durative action's start and end preferences).
struct ActionDomainData
{
    ConjunctiveConditionDomain precondition_domain;
    ConditionalEffectDomainMap effect_domains;
    ConstraintDomainMap preference_domains;

    static constexpr std::string_view name = "ActionDomainData";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"precondition_domain", &ActionDomainData::precondition_domain>,
                           urd::field<"effect_domains", &ActionDomainData::effect_domains>,
                           urd::field<"preference_domains", &ActionDomainData::preference_domains>> {};
    }
};

struct TaskVariableDomains
{
    PredicateDomainMap<formalism::StaticTag> static_predicate_domains;
    PredicateDomainMap<formalism::FluentTag> fluent_predicate_domains;
    PredicateDomainMap<formalism::DerivedTag> derived_predicate_domains;
    FunctionDomainMap<formalism::StaticTag> static_function_domains;
    FunctionDomainMap<formalism::FluentTag> fluent_function_domains;
    ActionDomainMap action_domains;
    AxiomDomainMap axiom_domains;
    /// The variables the quantifiers of the domain's and the task's constraints bind.
    ConstraintDomainMap constraint_domains;

    static constexpr std::string_view name = "TaskVariableDomains";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"static_predicate_domains", &TaskVariableDomains::static_predicate_domains>,
                           urd::field<"fluent_predicate_domains", &TaskVariableDomains::fluent_predicate_domains>,
                           urd::field<"derived_predicate_domains", &TaskVariableDomains::derived_predicate_domains>,
                           urd::field<"static_function_domains", &TaskVariableDomains::static_function_domains>,
                           urd::field<"fluent_function_domains", &TaskVariableDomains::fluent_function_domains>,
                           urd::field<"action_domains", &TaskVariableDomains::action_domains>,
                           urd::field<"axiom_domains", &TaskVariableDomains::axiom_domains>,
                           urd::field<"constraint_domains", &TaskVariableDomains::constraint_domains>> {};
    }
};

}

#endif
