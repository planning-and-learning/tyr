// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_BOUND_HPP_
#define TYR_FORMALISM_BOUND_HPP_

#include <limits>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/core/interval.hpp>

namespace tyr::formalism
{

/// The value of no bound.
inline constexpr ygg::float_t infinity = std::numeric_limits<ygg::float_t>::infinity();

/// A bound on a value: what a duration constraint gives (< and > strict) and what a difference of timepoints meets.
using Bound = ygg::Bound<ygg::float_t>;

/// No bound.
inline constexpr Bound unbounded = Bound::unbounded();

/// An interval of values, each end excluded where its bound is strict: a duration's, a timepoint's window.
using Interval = ygg::Interval<ygg::float_t>;

}

#endif
