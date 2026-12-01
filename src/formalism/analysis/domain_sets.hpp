// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_FORMALISM_ANALYSIS_DOMAIN_SETS_HPP_
#define TYR_SRC_FORMALISM_ANALYSIS_DOMAIN_SETS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/analysis/declarations.hpp"
#include "tyr/formalism/analysis/variable_domain.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/repository.hpp"

#include <algorithm>
#include <cstddef>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

// The domains of a program's and of a task's variables while they are computed (program_domains.cpp,
// task_domains.cpp): the objects each parameter may take, as sets, and their conversion to the public, sorted
// representation (tyr/formalism/analysis/variable_domain.hpp).

namespace tyr::formalism::analysis
{

template<typename Element, typename Payload>
struct TmpScoped
{
    urd::index<Element> element;
    Payload payload;
};

struct TmpVariableDomain
{
    urd::Store<urd::set<urd::index<formalism::Object>>> objects;
};

using TmpVariableDomainList = urd::Store<urd::sequence<TmpVariableDomain>>;

template<typename Element>
using TmpSimpleScopedDomain = TmpScoped<Element, TmpVariableDomainList>;

template<typename Element>
using TmpSimpleScopedDomainMap = urd::Store<urd::map<urd::index<Element>, TmpVariableDomainList>>;

template<formalism::FactKind T>
using TmpPredicateDomainMap = TmpSimpleScopedDomainMap<formalism::Predicate<T>>;

template<formalism::FactKind T>
using TmpFunctionDomainMap = TmpSimpleScopedDomainMap<formalism::Function<T>>;

inline VariableDomain to_variable_domain(const TmpVariableDomain& domain)
{
    auto objects = urd::Store<urd::sequence<urd::index<formalism::Object>>>(domain.objects.begin(), domain.objects.end());
    std::sort(objects.begin(), objects.end());
    return VariableDomain { std::move(objects) };
}

inline VariableDomainList to_variable_domain_list(const TmpVariableDomainList& domains)
{
    auto result = VariableDomainList {};
    result.reserve(domains.size());

    for (const auto& domain : domains)
        result.push_back(to_variable_domain(domain));

    return result;
}

inline TmpVariableDomainList to_tmp_variable_domain_list(const VariableDomainList& domains)
{
    auto result = TmpVariableDomainList(domains.size());
    for (size_t parameter = 0; parameter < domains.size(); ++parameter)
        result[parameter].objects.insert(domains[parameter].objects.begin(), domains[parameter].objects.end());
    return result;
}

template<formalism::FactKind T>
PredicateDomainMap<T> to_predicate_domain_map(const TmpPredicateDomainMap<T>& domains)
{
    auto result = PredicateDomainMap<T> {};
    result.reserve(domains.size());

    for (const auto& [predicate, variable_domains] : domains)
        result.emplace(predicate, to_variable_domain_list(variable_domains));

    return result;
}

template<formalism::FactKind T>
FunctionDomainMap<T> to_function_domain_map(const TmpFunctionDomainMap<T>& domains)
{
    auto result = FunctionDomainMap<T> {};
    result.reserve(domains.size());

    for (const auto& [function, variable_domains] : domains)
        result.emplace(function, to_variable_domain_list(variable_domains));

    return result;
}

/// The steps both domain computations (a task's and a program's) take over the records they share.
namespace domain_steps
{

/**
 * Initialization of temporary maps.
 */

template<formalism::FactKind T>
TmpPredicateDomainMap<T> initialize_predicate_domain_sets(formalism::PredicateListView<T> predicates)
{
    auto predicate_domain_sets = TmpPredicateDomainMap<T> {};
    predicate_domain_sets.reserve(predicates.size());

    for (const auto predicate : predicates)
        predicate_domain_sets.emplace(predicate.index(), TmpVariableDomainList(predicate.arity()));

    return predicate_domain_sets;
}

/// Adds a ground atom's objects to its predicate's domains, each at its position.
template<formalism::FactKind T>
void insert_into_predicate_domain_sets(formalism::AtomView<GroundTag, T> atom, TmpPredicateDomainMap<T>& predicate_domain_sets)
{
    auto& variable_domains = predicate_domain_sets.at(atom.predicate().index());

    auto pos = size_t { 0 };
    for (const auto object : atom.row().template resolve<formalism::Object>())
        variable_domains[pos++].objects.insert(object.index());
}

template<formalism::FactKind T>
void insert_into_predicate_domain_sets(formalism::AtomListView<GroundTag, T> atoms, TmpPredicateDomainMap<T>& predicate_domain_sets)
{
    for (const auto atom : atoms)
        insert_into_predicate_domain_sets(atom, predicate_domain_sets);
}

template<formalism::FactKind T>
TmpFunctionDomainMap<T> initialize_function_domain_sets(formalism::FunctionListView<T> functions)
{
    auto function_domain_sets = TmpFunctionDomainMap<T> {};
    function_domain_sets.reserve(functions.size());

    for (const auto function : functions)
        function_domain_sets.emplace(function.index(), TmpVariableDomainList(function.arity()));

    return function_domain_sets;
}

/// Adds a ground function term value's objects to its function's domains, each at its position.
template<formalism::FactKind T>
void insert_into_function_domain_sets(formalism::FunctionTermValueView<GroundTag, T> term_value, TmpFunctionDomainMap<T>& function_domain_sets)
{
    const auto fterm = term_value.fterm();
    // A function the domain does not declare (PPDDL's (reward), which a task's :rewards provides) bounds no variable.
    const auto found = function_domain_sets.find(fterm.function().index());
    if (found == function_domain_sets.end())
        return;
    auto& variable_domains = found->second;

    auto pos = size_t { 0 };
    for (const auto object : fterm.row().template resolve<formalism::Object>())
        variable_domains[pos++].objects.insert(object.index());
}

template<formalism::FactKind T>
void insert_into_function_domain_sets(formalism::FunctionTermValueListView<GroundTag, T> fterm_values, TmpFunctionDomainMap<T>& function_domain_sets)
{
    for (const auto term_value : fterm_values)
        insert_into_function_domain_sets(term_value, function_domain_sets);
}

template<typename Fn>
void for_each_term_with_position(Fn fn, formalism::TermListView terms)
{
    size_t pos = 0;
    for (const auto term : terms)
    {
        visit([&](auto&& arg) { fn(pos, arg); }, term);
        ++pos;
    }
}

/**
 * Policies
 */

struct InsertConstantPolicy
{
    TmpPredicateDomainMap<formalism::StaticTag>* static_predicate_domain_sets;
    TmpPredicateDomainMap<formalism::FluentTag>* fluent_predicate_domain_sets;
    TmpPredicateDomainMap<formalism::DerivedTag>* derived_predicate_domain_sets;
    TmpFunctionDomainMap<formalism::StaticTag>* static_function_domain_sets;
    TmpFunctionDomainMap<formalism::FluentTag>* fluent_function_domain_sets;

    template<typename Element>
    [[nodiscard]] bool should_skip(Element) const
    { return false; }

    [[nodiscard]] bool should_skip(formalism::FunctionView<formalism::FluentTag>) const { return true; }

    [[nodiscard]] auto& domains(formalism::PredicateView<formalism::StaticTag>) const { return *static_predicate_domain_sets; }

    [[nodiscard]] auto& domains(formalism::PredicateView<formalism::FluentTag>) const { return *fluent_predicate_domain_sets; }

    [[nodiscard]] auto& domains(formalism::PredicateView<formalism::DerivedTag>) const { return *derived_predicate_domain_sets; }

    [[nodiscard]] auto& domains(formalism::FunctionView<formalism::StaticTag>) const { return *static_function_domain_sets; }

    [[nodiscard]] auto& domains(formalism::FunctionView<formalism::FluentTag>) const { return *fluent_function_domain_sets; }

    template<typename Symbol>
    void on_object(size_t pos, formalism::ObjectView object, Symbol symbol)
    {
        auto& domain = domains(symbol).at(symbol.index())[pos];
        domain.objects.insert(object.index());
    }

    template<typename Symbol>
    void on_parameter(size_t, formalism::ParameterPosition, Symbol)
    {
    }
};

struct RestrictPolicy
{
    const TmpPredicateDomainMap<formalism::StaticTag>* static_predicate_domain_sets;
    const TmpPredicateDomainMap<formalism::FluentTag>* fluent_predicate_domain_sets;
    const TmpPredicateDomainMap<formalism::DerivedTag>* derived_predicate_domain_sets;
    const TmpFunctionDomainMap<formalism::StaticTag>* static_function_domain_sets;
    const TmpFunctionDomainMap<formalism::FluentTag>* fluent_function_domain_sets;
    TmpVariableDomainList* parameter_domains;

    template<typename Element>
    [[nodiscard]] bool should_skip(Element) const
    { return false; }

    template<formalism::FactKind T>
    [[nodiscard]] bool should_skip(formalism::LiteralView<LiftedTag, T> literal) const
    { return !literal.polarity(); }

    [[nodiscard]] bool should_skip(formalism::FunctionView<formalism::FluentTag>) const { return true; }

    [[nodiscard]] const auto& domains(formalism::PredicateView<formalism::StaticTag>) const { return *static_predicate_domain_sets; }

    [[nodiscard]] const auto& domains(formalism::PredicateView<formalism::FluentTag>) const { return *fluent_predicate_domain_sets; }

    [[nodiscard]] const auto& domains(formalism::PredicateView<formalism::DerivedTag>) const { return *derived_predicate_domain_sets; }

    [[nodiscard]] const auto& domains(formalism::FunctionView<formalism::StaticTag>) const { return *static_function_domain_sets; }

    [[nodiscard]] const auto& domains(formalism::FunctionView<formalism::FluentTag>) const { return *fluent_function_domain_sets; }

    template<typename Symbol>
    void on_object(size_t, formalism::ObjectView, Symbol)
    {
    }

    template<typename Symbol>
    void on_parameter(size_t pos, formalism::ParameterPosition param, Symbol symbol)
    {
        auto& parameter_domain = (*parameter_domains)[param.value];
        const auto& symbol_domain = domains(symbol).at(symbol.index())[pos];
        erase_if(parameter_domain.objects, [&](const auto& object) { return !symbol_domain.objects.contains(object); });
    }
};

struct LiftPolicy
{
    TmpPredicateDomainMap<formalism::StaticTag>* static_predicate_domain_sets;
    TmpPredicateDomainMap<formalism::FluentTag>* fluent_predicate_domain_sets;
    TmpPredicateDomainMap<formalism::DerivedTag>* derived_predicate_domain_sets;
    TmpFunctionDomainMap<formalism::StaticTag>* static_function_domain_sets;
    TmpFunctionDomainMap<formalism::FluentTag>* fluent_function_domain_sets;
    const TmpVariableDomainList* parameter_domains;

    template<typename Element>
    [[nodiscard]] bool should_skip(Element) const
    { return false; }

    [[nodiscard]] bool should_skip(formalism::FunctionView<formalism::StaticTag>) const { return true; }

    [[nodiscard]] auto& domains(formalism::PredicateView<formalism::StaticTag>) const { return *static_predicate_domain_sets; }

    [[nodiscard]] auto& domains(formalism::PredicateView<formalism::FluentTag>) const { return *fluent_predicate_domain_sets; }

    [[nodiscard]] auto& domains(formalism::PredicateView<formalism::DerivedTag>) const { return *derived_predicate_domain_sets; }

    [[nodiscard]] auto& domains(formalism::FunctionView<formalism::StaticTag>) const { return *static_function_domain_sets; }

    [[nodiscard]] auto& domains(formalism::FunctionView<formalism::FluentTag>) const { return *fluent_function_domain_sets; }

    template<typename Symbol>
    void on_object(size_t pos, formalism::ObjectView object, Symbol symbol)
    {
        auto& domain = domains(symbol).at(symbol.index())[pos];
        domain.objects.insert(object.index());
    }

    template<typename Symbol>
    void on_parameter(size_t pos, formalism::ParameterPosition param, Symbol symbol)
    {
        auto& domain = domains(symbol).at(symbol.index())[pos];
        {
            const auto& source = (*parameter_domains)[param.value].objects;
            domain.objects.insert(source.begin(), source.end());
        }
    }
};

/**
 * Policy traversal
 */

template<typename Policy>
void apply_policy(formalism::FunctionExpressionView<LiftedTag> element, Policy& policy);

template<typename Policy>
void apply_policy(ygg::float_t, Policy&)
{
}

template<typename Policy>
void apply_policy(formalism::Duration, Policy&)
{
}

template<typename Policy>
void apply_policy(formalism::UnaryOperatorView<LiftedTag, ::tyr::formalism::ArithmeticOperatorKind> element, Policy& policy)
{ apply_policy(element.operand(), policy); }

template<formalism::OperatorKind O, typename Policy>
void apply_policy(formalism::BinaryOperatorView<LiftedTag, O> element, Policy& policy)
{
    apply_policy(element.left_operand(), policy);
    apply_policy(element.right_operand(), policy);
}

template<typename Policy>
void apply_policy(formalism::MultiOperatorView<LiftedTag, ::tyr::formalism::ArithmeticOperatorKind> element, Policy& policy)
{
    for (const auto arg : element.operands())
        apply_policy(arg, policy);
}

template<formalism::FactKind T, typename Policy>
void apply_policy(formalism::AtomView<LiftedTag, T> element, Policy& policy)
{
    const auto predicate = element.predicate();

    if (policy.should_skip(predicate))
        return;

    for_each_term_with_position(
        [&]<typename Alternative>(size_t pos, const Alternative& arg)
        {
            if constexpr (std::is_same_v<Alternative, formalism::ObjectView>)
            {
                policy.on_object(pos, arg, predicate);
            }
            else if constexpr (std::is_same_v<Alternative, formalism::ParameterPosition>)
            {
                policy.on_parameter(pos, arg, predicate);
            }
            else
            {
                static_assert(false, "Missing case");
            }
        },
        element.terms());
}

template<formalism::FactKind T, typename Policy>
void apply_policy(formalism::LiteralView<LiftedTag, T> element, Policy& policy)
{
    if (policy.should_skip(element))
        return;

    apply_policy(element.atom(), policy);
}

template<formalism::FactKind T, typename Policy>
void apply_policy(formalism::FunctionTermView<LiftedTag, T> element, Policy& policy)
{
    const auto function = element.function();

    if (policy.should_skip(function))
        return;

    for_each_term_with_position(
        [&]<typename Alternative>(size_t pos, const Alternative& arg)
        {
            if constexpr (std::is_same_v<Alternative, formalism::ObjectView>)
            {
                policy.on_object(pos, arg, function);
            }
            else if constexpr (std::is_same_v<Alternative, formalism::ParameterPosition>)
            {
                policy.on_parameter(pos, arg, function);
            }
            else
            {
                static_assert(false, "Missing case");
            }
        },
        element.terms());
}

template<formalism::FactKind T, typename Policy>
void apply_policy(formalism::NumericEffectView<LiftedTag, T> element, Policy& policy)
{
    apply_policy(element.fterm(), policy);
    apply_policy(element.fexpr(), policy);
}

template<typename Policy>
void apply_policy(formalism::FunctionExpressionView<LiftedTag> element, Policy& policy)
{
    visit([&](auto&& arg) { apply_policy(arg, policy); }, element);
}

}  // namespace domain_steps

}  // namespace tyr::formalism::analysis

#endif
