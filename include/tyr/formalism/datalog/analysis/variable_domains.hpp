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

#ifndef TYR_FORMALISM_DATALOG_ANALYSIS_VARIABLE_DOMAINS_HPP_
#define TYR_FORMALISM_DATALOG_ANALYSIS_VARIABLE_DOMAINS_HPP_

#include "tyr/formalism/analysis/declarations.hpp"
#include "tyr/formalism/datalog/analysis/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <concepts>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>

namespace tyr::formalism::analysis
{

struct ProgramVariableDomains
{
    PredicateDomainMap<formalism::StaticTag> static_predicate_domains;
    PredicateDomainMap<formalism::FluentTag> fluent_predicate_domains;
    PredicateDomainMap<formalism::DerivedTag> derived_predicate_domains;
    FunctionDomainMap<formalism::StaticTag> static_function_domains;
    FunctionDomainMap<formalism::FluentTag> fluent_function_domains;
    RuleDomainMap rule_domains;

    static constexpr std::string_view name = "ProgramVariableDomains";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"static_predicate_domains", &ProgramVariableDomains::static_predicate_domains>,
                           urd::field<"fluent_predicate_domains", &ProgramVariableDomains::fluent_predicate_domains>,
                           urd::field<"derived_predicate_domains", &ProgramVariableDomains::derived_predicate_domains>,
                           urd::field<"static_function_domains", &ProgramVariableDomains::static_function_domains>,
                           urd::field<"fluent_function_domains", &ProgramVariableDomains::fluent_function_domains>,
                           urd::field<"rule_domains", &ProgramVariableDomains::rule_domains>> {};
    }
};

/// The domains of the predicates of kind F of a program.
template<formalism::FactKind F>
const PredicateDomainMap<F>& get_predicate_domains(const ProgramVariableDomains& domains) noexcept
{
    if constexpr (std::same_as<F, formalism::StaticTag>)
        return domains.static_predicate_domains;
    else if constexpr (std::same_as<F, formalism::FluentTag>)
        return domains.fluent_predicate_domains;
    else
        return domains.derived_predicate_domains;
}

/// The domains of the functions of kind F of a program: static and fluent ones.
template<formalism::FactKind F>
const FunctionDomainMap<F>& get_function_domains(const ProgramVariableDomains& domains) noexcept
{
    if constexpr (std::same_as<F, formalism::StaticTag>)
        return domains.static_function_domains;
    else
        return domains.fluent_function_domains;
}

}

#endif
