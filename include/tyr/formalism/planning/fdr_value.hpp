// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_FDR_VALUE_HPP_
#define TYR_FORMALISM_PLANNING_FDR_VALUE_HPP_

#include <yggdrasil/core/unsigned_integer.hpp>

namespace tyr::formalism
{
/// A variable's value: a nonnegative integer of its own type. Value 0, none(), is the variable's none value.
struct FDRValue : ygg::UnsignedInteger<FDRValue>
{
    using UnsignedInteger::UnsignedInteger;

    static constexpr FDRValue none() noexcept { return FDRValue { 0 }; }
};

}

#endif
