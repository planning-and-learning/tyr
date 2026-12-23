// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_FORMALISM_ANALYSIS_CARDINALITY_HPP_
#define TYR_SRC_FORMALISM_ANALYSIS_CARDINALITY_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/expression_arity.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/unification/match.hpp"
#include "tyr/formalism/unification/term_operations.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <set>
#include <type_traits>
#include <urd/config.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::formalism::analysis::detail
{

using Variables = std::set<ParameterPosition>;

/// A set of tuples of objects over variables, in ascending order of the variables.
class Relation
{
public:
    using Tuple = urd::Store<urd::sequence<ygg::uint_t>>;
    using Tuples = urd::Store<urd::set<Tuple>>;

    Relation(Variables variables, Tuples tuples) : m_variables(std::move(variables)), m_tuples(std::move(tuples)) {}

    /// The bindings of the atom's variables under which it is one of the rows, which are those of its predicate.
    template<typename AtomView, std::ranges::input_range Rows>
    static Relation match(AtomView atom, Rows&& rows)
    {
        const auto parameter_set = collect_parameters(atom);
        auto variables = Variables(parameter_set.begin(), parameter_set.end());
        auto pattern = urd::Store<urd::sequence<Term>> {};
        for (const auto term : atom.terms())
            // ponytail: urd::assign writes std::variants, not a Store's flat variant; the term's key written by hand.
            std::visit(
                [&pattern](const auto& alternative)
                {
                    if constexpr (std::same_as<std::remove_cvref_t<decltype(alternative)>, ParameterPosition>)
                        pattern.emplace_back(alternative);
                    else
                        pattern.emplace_back(alternative.index());
                },
                term);

        const auto unbound = unification::SubstitutionFunction<Term>(ParameterList(variables.begin(), variables.end()));
        auto tuples = Tuples {};
        auto element = urd::Store<urd::sequence<Term>> {};
        for (const auto row : rows)
        {
            element.clear();
            for (const auto object : row.template get<urd::index<Object>>())
                element.emplace_back(object);
            if (const auto substitution = unification::match(pattern, element, unbound))
            {
                auto tuple = Tuple {};
                for (const auto variable : variables)
                {
                    const auto& value = (*substitution)[variable];
                    URD_ASSUME(value.has_value());  ///< A match binds every variable of the pattern.
                    tuple.push_back(static_cast<ygg::uint_t>(unification::object(*value).value));
                }
                tuples.insert(std::move(tuple));
            }
        }
        return Relation(std::move(variables), std::move(tuples));
    }

    [[nodiscard]] const Variables& variables() const noexcept { return m_variables; }
    [[nodiscard]] const Tuples& tuples() const& noexcept { return m_tuples; }
    /// By value: a loop over the tuples of a temporary would outlive them.
    [[nodiscard]] Tuples tuples() && noexcept { return std::move(m_tuples); }

    /// The relation over the given ones of its variables.
    [[nodiscard]] Relation project(const Variables& variables) const
    {
        auto columns = std::vector<size_t> {};
        for (const auto variable : variables)
        {
            assert(m_variables.contains(variable));
            columns.push_back(static_cast<size_t>(std::distance(m_variables.begin(), m_variables.find(variable))));
        }
        auto tuples = Tuples {};
        for (const auto& source : m_tuples)
        {
            auto tuple = Tuple {};
            for (const auto column : columns)
                tuple.push_back(source[column]);
            tuples.insert(std::move(tuple));
        }
        return Relation(variables, std::move(tuples));
    }

private:
    Variables m_variables;
    Tuples m_tuples;
};

/// Estimates the number of tuples in the join of relations from average degrees, without computing the join.
///
/// Let n(l, Z) = |l projected to Z|. Once the variables Y of a relation l are bound, l leaves for its variable x on average
///
///     d(x | l, Y) = n(l, Y + {x}) / n(l, Y)
///
/// objects, the average degree of x. The estimate binds the variables x_1, ..., x_n one by one:
///
///     E = m_1(x_1) * ... * m_n(x_n)            x_k = the unbound variable with the smallest m_k
///     m_k(x) = the minimum of m_1(x), and over the relations l with x and i <= k, of d(x | l, {x_1, ..., x_(i-1)} & V(l))
///
/// where m_1(x) is given: the number of objects, or fewer if other relations restrict x as well. E is exact for a single relation, and neither an upper nor a
/// lower bound in general: the averages are over the tuples of one relation, not over those of the join.
class CardinalityEstimator
{
public:
    /// The variables are 0, ..., num_variables - 1, and each takes at most num_objects objects, and those that the relations admit.
    template<std::ranges::forward_range Relations>
    CardinalityEstimator(size_t num_variables, size_t num_objects, Relations&& relations) : m_first(num_variables, static_cast<double>(num_objects))
    {
        for (const Relation& relation : relations)
            tighten(m_first, relation, relation.variables(), {});
    }

    [[nodiscard]] size_t num_variables() const noexcept { return m_first.size(); }

    /// E for the join of the relations, over the variables, which include those of the relations.
    template<std::ranges::forward_range Relations>
    [[nodiscard]] double estimate(Variables variables, Relations&& relations) const
    {
        auto m = m_first;
        auto bound = Variables {};
        auto result = 1.0;
        while (!variables.empty())
        {
            const auto x = *std::ranges::min_element(variables, {}, [&](const auto variable) { return m[variable.value]; });
            result *= m[x.value];
            variables.erase(x);
            bound.insert(x);
            for (const Relation& relation : relations)
                if (relation.variables().contains(x))
                    tighten(m, relation, variables, bound);
        }
        return result;
    }

private:
    /// Lowers m(x) to d(x | relation, bound) for each unbound variable x of the relation.
    static void tighten(std::vector<double>& m, const Relation& relation, const Variables& unbound, const Variables& bound)
    {
        auto Y = Variables {};
        std::ranges::set_intersection(bound, relation.variables(), std::inserter(Y, Y.end()));
        auto xs = Variables {};
        std::ranges::set_intersection(unbound, relation.variables(), std::inserter(xs, xs.end()));
        if (xs.empty())
            return;
        const auto num_bindings = relation.project(Y).tuples().size();
        for (const auto x : xs)
        {
            auto Yx = Y;
            Yx.insert(x);
            const auto degree = num_bindings == 0 ? 0.0 : static_cast<double>(relation.project(Yx).tuples().size()) / static_cast<double>(num_bindings);
            m[x.value] = std::min(m[x.value], degree);
        }
    }

    /// m_1.
    std::vector<double> m_first;
};

}

#endif
