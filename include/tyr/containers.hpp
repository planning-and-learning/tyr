// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_CONTAINERS_HPP_
#define TYR_CONTAINERS_HPP_

#include <cstddef>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr
{

/// Element `pos` of `vec`, `default_value` past its end.
template<typename T>
T get(std::size_t pos, const urd::Store<urd::sequence<T>>& vec, const T& default_value) noexcept
{
    if (pos >= vec.size())
        return default_value;
    return vec[pos];
}

/// Sets element `pos` of `vec` to `value`, growing it with `default_value` if needed.
template<class T>
void set(std::size_t pos, const T& value, urd::Store<urd::sequence<T>>& vec, const T& default_value)
{
    if (pos >= vec.size())
        vec.resize(pos + 1, default_value);
    vec[pos] = value;
}

}

#endif
