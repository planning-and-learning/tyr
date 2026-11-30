// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PARAMETER_POSITION_HPP_
#define TYR_FORMALISM_PARAMETER_POSITION_HPP_

#include <fmt/base.h>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/unsigned_integer.hpp>

namespace tyr::formalism
{
/// A parameter's position: a nonnegative integer of its own type (no index: nothing resolves it).
struct ParameterPosition : ygg::UnsignedInteger<ParameterPosition>
{
    using UnsignedInteger::UnsignedInteger;
};

using ParameterList = urd::Store<urd::sequence<ParameterPosition>>;

}

/// A parameter by its index, ?x<index>: a lifted atom or function term writes it as the variable its parameters name.
template<>
struct fmt::formatter<tyr::formalism::ParameterPosition, char>
{
    constexpr fmt::format_parse_context::iterator parse(fmt::format_parse_context& context) const { return context.begin(); }

    fmt::format_context::iterator format(const tyr::formalism::ParameterPosition& value, fmt::format_context& context) const;
};

#endif
