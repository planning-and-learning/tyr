// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_UNIFICATION_STRUCTURE_TRAITS_IMPL_HPP_
#define TYR_FORMALISM_UNIFICATION_STRUCTURE_TRAITS_IMPL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/unification/structure_traits.hpp"

#include <cstddef>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism::unification
{

template<typename T>
struct structure_traits<urd::Store<urd::sequence<T>>>
{
    template<typename F>
    static bool zip_terms(const urd::Store<urd::sequence<T>>& lhs, const urd::Store<urd::sequence<T>>& rhs, F f)
    {
        if (lhs.size() != rhs.size())
            return false;

        for (size_t i = 0; i < lhs.size(); ++i)
        {
            if (!tyr::formalism::unification::zip_terms(lhs[i], rhs[i], f))
                return false;
        }

        return true;
    }

    template<typename F>
    static urd::Store<urd::sequence<T>> transform_terms(const urd::Store<urd::sequence<T>>& values, F f)
    {
        urd::Store<urd::sequence<T>> result;
        result.reserve(values.size());

        for (const auto& value : values)
            result.push_back(tyr::formalism::unification::transform_terms(value, f));

        return result;
    }
};

template<typename T, typename F>
bool zip_terms(const T& lhs, const T& rhs, F f)
{ return structure_traits<T>::zip_terms(lhs, rhs, f); }

template<typename T, typename F>
T transform_terms(const T& value, F f)
{ return structure_traits<T>::transform_terms(value, f); }

}  // namespace tyr::formalism::unification

#endif