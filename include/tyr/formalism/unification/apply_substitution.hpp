// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_UNIFICATION_APPLY_SUBSTITUTION_HPP_
#define TYR_FORMALISM_UNIFICATION_APPLY_SUBSTITUTION_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/unification/structure_traits.hpp"
#include "tyr/formalism/unification/structure_traits_impl.hpp"
#include "tyr/formalism/unification/substitution.hpp"
#include "tyr/formalism/unification/term_operations.hpp"

#include <algorithm>
#include <cassert>
#include <urd/config.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::unification
{

[[nodiscard]] inline Term apply_substitution_once(const Term& term, const SubstitutionFunction<Term>& rho)
{
    if (!is_parameter(term))
        return term;

    const auto p = parameter(term);
    if (!rho.is_bound(p))
        return term;

    const auto& value = rho[p];
    URD_ASSUME(value.has_value());
    return Term(*value);
}

template<TermUnifiableStructure T>
[[nodiscard]] T apply_substitution_once(const T& value, const SubstitutionFunction<Term>& rho)
{
    return transform_terms(value, [&](const Term& term) { return apply_substitution_once(term, rho); });
}

[[nodiscard]] inline Term apply_substitution(const Term& term, const SubstitutionFunction<Term>& rho) { return apply_substitution_once(term, rho); }

template<TermUnifiableStructure T>
[[nodiscard]] T apply_substitution(const T& value, const SubstitutionFunction<Term>& rho)
{ return apply_substitution_once(value, rho); }

[[nodiscard]] inline Term apply_substitution_fixpoint(const Term& term, const SubstitutionFunction<Term>& rho)
{
    auto current = term;
    auto seen = urd::Store<urd::sequence<ParameterPosition>> {};

    while (is_parameter(current))
    {
        const auto p = parameter(current);

        // Stop on cycles and return the repeated parameter unchanged.
        if (std::find(seen.begin(), seen.end(), p) != seen.end())
            return current;

        seen.push_back(p);

        if (!rho.is_bound(p))
            return current;

        const auto& value = rho[p];
        URD_ASSUME(value.has_value());
        current = Term(*value);
    }

    return current;
}

template<TermUnifiableStructure T>
[[nodiscard]] T apply_substitution_fixpoint(const T& value, const SubstitutionFunction<Term>& rho)
{
    return transform_terms(value, [&](const Term& term) { return apply_substitution_fixpoint(term, rho); });
}

[[nodiscard]] inline SubstitutionFunction<Term> compose_substitutions(const SubstitutionFunction<Term>& outer, const SubstitutionFunction<Term>& inner)
{
    auto parameters = urd::Store<urd::sequence<ParameterPosition>> {};
    parameters.reserve(inner.parameters().size() + outer.parameters().size());

    const auto append_unique = [&](const auto& source)
    {
        for (const auto parameter : source.parameters())
        {
            if (std::find(parameters.begin(), parameters.end(), parameter) == parameters.end())
                parameters.push_back(parameter);
        }
    };

    append_unique(inner);
    append_unique(outer);

    auto result = SubstitutionFunction<Term>(parameters);

    // The resulting substitution applies `inner` first and `outer` second.
    for (const auto parameter : result.parameters())
    {
        auto value = Term(parameter);
        value = apply_substitution_fixpoint(apply_substitution_fixpoint(value, inner), outer);

        if (value != Term(parameter))
        {
            [[maybe_unused]] const auto inserted = result.assign(parameter, value);
            assert(inserted);
        }
    }

    return result;
}

}  // namespace tyr::formalism::unification

#endif
