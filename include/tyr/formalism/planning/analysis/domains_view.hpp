// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ANALYSIS_DOMAINS_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_ANALYSIS_DOMAINS_VIEW_HPP_

#include "tyr/formalism/analysis/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/analysis/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>

namespace tyr::formalism::analysis
{

struct TaskVariableDomainsView
{
    using C = formalism::Repository;

    PredicateDomainViewMap<formalism::StaticTag, C> static_predicate_domains;
    PredicateDomainViewMap<formalism::FluentTag, C> fluent_predicate_domains;
    PredicateDomainViewMap<formalism::DerivedTag, C> derived_predicate_domains;
    FunctionDomainViewMap<formalism::StaticTag, C> static_function_domains;
    FunctionDomainViewMap<formalism::FluentTag, C> fluent_function_domains;
    ActionDomainViewMap<C> action_domains;
    AxiomDomainViewMap<C> axiom_domains;
    ConstraintDomainViewMap<C> constraint_domains;

    static constexpr std::string_view name = "TaskVariableDomainsView";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"static_predicate_domains", &TaskVariableDomainsView::static_predicate_domains>,
                           urd::field<"fluent_predicate_domains", &TaskVariableDomainsView::fluent_predicate_domains>,
                           urd::field<"derived_predicate_domains", &TaskVariableDomainsView::derived_predicate_domains>,
                           urd::field<"static_function_domains", &TaskVariableDomainsView::static_function_domains>,
                           urd::field<"fluent_function_domains", &TaskVariableDomainsView::fluent_function_domains>,
                           urd::field<"action_domains", &TaskVariableDomainsView::action_domains>,
                           urd::field<"axiom_domains", &TaskVariableDomainsView::axiom_domains>,
                           urd::field<"constraint_domains", &TaskVariableDomainsView::constraint_domains>> {};
    }
};

}

#endif
