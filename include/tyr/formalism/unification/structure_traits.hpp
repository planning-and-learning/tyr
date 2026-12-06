// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_UNIFICATION_STRUCTURE_TRAITS_HPP_
#define TYR_FORMALISM_UNIFICATION_STRUCTURE_TRAITS_HPP_

#include "tyr/formalism/declarations.hpp"

#include <concepts>
#include <urd/elements/flat_containers.hpp>

namespace tyr::formalism::unification
{

template<typename T>
struct structure_traits;

/// @brief Base case for unification: structures that are directly represented by terms.
template<>
struct structure_traits<Term>
{
    template<typename F>
    static bool zip_terms(const Term& lhs, const Term& rhs, F f)
    { return f(lhs, rhs); }

    template<typename F>
    static Term transform_terms(const Term& value, F f)
    { return f(value); }
};

/// @brief Free helper function to zip terms and template argument deduction.
template<typename T, typename F>
bool zip_terms(const T& lhs, const T& rhs, F f);

/// @brief Free helper function to transform terms and template argument deduction.
template<typename T, typename F>
T transform_terms(const T& value, F f);

namespace detail
{
struct ZipProbe
{
    bool operator()(const Term&, const Term&) const { return true; }
};

struct TransformProbe
{
    Term operator()(const Term& term) const { return term; }
};
}  // namespace detail

template<typename T>
concept TermUnifiableStructure = requires(const T& lhs, const T& rhs) {
    { structure_traits<T>::zip_terms(lhs, rhs, detail::ZipProbe {}) } -> std::same_as<bool>;
    { structure_traits<T>::transform_terms(lhs, detail::TransformProbe {}) } -> std::same_as<T>;
};

}  // namespace tyr::formalism::unification

#endif