// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_BOOLEAN_OPERATOR_UTILS_HPP_
#define TYR_FORMALISM_BOOLEAN_OPERATOR_UTILS_HPP_

#include "tyr/formalism/enums.hpp"

#include <cmath>
#include <concepts>
#include <stdexcept>
#include <yggdrasil/core/closed_interval.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::formalism
{

/// Exact comparisons; floating-point types compare within ygg::FloatTolerance (the specialization below).
template<typename T>
struct FloatCmp
{
    static bool eq(T a, T b) noexcept { return a == b; }

    static bool ne(T a, T b) noexcept { return a != b; }

    static bool le(T a, T b) noexcept { return a <= b; }

    static bool lt(T a, T b) noexcept { return a < b; }

    static bool ge(T a, T b) noexcept { return a >= b; }

    static bool gt(T a, T b) noexcept { return a > b; }
};

template<std::floating_point T>
struct FloatCmp<T>
{
    static T tol(T a, T b) noexcept { return ygg::FloatTolerance<T>::tolerance(a, b); }

    /// The relative tolerance is infinite for infinite operands, which would swallow every strict
    /// comparison against a free-growth widened bound, e.g. gt(inf, 0) becomes inf > inf.
    static bool exact(T a, T b) noexcept { return std::isinf(a) || std::isinf(b); }

    static bool eq(T a, T b) noexcept { return exact(a, b) ? a == b : std::abs(a - b) <= tol(a, b); }

    static bool ne(T a, T b) noexcept { return !eq(a, b); }

    static bool le(T a, T b) noexcept { return exact(a, b) ? a <= b : a <= b + tol(a, b); }

    static bool lt(T a, T b) noexcept { return exact(a, b) ? a < b : a < b - tol(a, b); }

    static bool ge(T a, T b) noexcept { return exact(a, b) ? a >= b : a + tol(a, b) >= b; }

    static bool gt(T a, T b) noexcept { return exact(a, b) ? a > b : a > b + tol(a, b); }
};

/// The comparison that holds exactly where `comparator` does not (as tyr decides comparisons: within its tolerance).
inline BooleanOperatorKind negated(BooleanOperatorKind comparator)
{
    switch (comparator)
    {
        case BooleanOperatorKind::Eq:
            return BooleanOperatorKind::Ne;
        case BooleanOperatorKind::Ne:
            return BooleanOperatorKind::Eq;
        case BooleanOperatorKind::Lt:
            return BooleanOperatorKind::Ge;
        case BooleanOperatorKind::Ge:
            return BooleanOperatorKind::Lt;
        case BooleanOperatorKind::Le:
            return BooleanOperatorKind::Gt;
        case BooleanOperatorKind::Gt:
            return BooleanOperatorKind::Le;
    }
    throw std::logic_error("negated: unknown comparator.");
}

/// A comparison with its sides swapped (a < b iff b > a).
inline BooleanOperatorKind flipped(BooleanOperatorKind comparator)
{
    switch (comparator)
    {
        case BooleanOperatorKind::Le:
            return BooleanOperatorKind::Ge;
        case BooleanOperatorKind::Lt:
            return BooleanOperatorKind::Gt;
        case BooleanOperatorKind::Ge:
            return BooleanOperatorKind::Le;
        case BooleanOperatorKind::Gt:
            return BooleanOperatorKind::Lt;
        case BooleanOperatorKind::Eq:
        case BooleanOperatorKind::Ne:
            return comparator;
    }
    throw std::logic_error("flipped: unknown comparator.");
}

/// Which bounds `x comparator value` puts on x: a lower one, an upper one, and whether they exclude the value.
struct ComparatorBounds
{
    bool lower = false;
    bool upper = false;
    bool strict = false;
};

/// The bounds `x comparator value` puts on x (>=, >: lower; <=, <: upper; =: both; < and >: strict). `!=` bounds no
/// interval (it excludes one point): std::logic_error.
inline ComparatorBounds bounds_of(BooleanOperatorKind comparator)
{
    switch (comparator)
    {
        case BooleanOperatorKind::Eq:
            return ComparatorBounds { true, true, false };
        case BooleanOperatorKind::Ge:
            return ComparatorBounds { true, false, false };
        case BooleanOperatorKind::Gt:
            return ComparatorBounds { true, false, true };
        case BooleanOperatorKind::Le:
            return ComparatorBounds { false, true, false };
        case BooleanOperatorKind::Lt:
            return ComparatorBounds { false, true, true };
        case BooleanOperatorKind::Ne:
            break;
    }
    throw std::logic_error("bounds_of: != bounds no interval.");
}

/**
 * Scalar comparisons
 */

template<typename T>
bool apply(BooleanOperatorKind op, T lhs, T rhs)
{
    switch (op)
    {
        case BooleanOperatorKind::Eq:
            return FloatCmp<T>::eq(lhs, rhs);
        case BooleanOperatorKind::Ne:
            return FloatCmp<T>::ne(lhs, rhs);
        case BooleanOperatorKind::Le:
            return FloatCmp<T>::le(lhs, rhs);
        case BooleanOperatorKind::Lt:
            return FloatCmp<T>::lt(lhs, rhs);
        case BooleanOperatorKind::Ge:
            return FloatCmp<T>::ge(lhs, rhs);
        case BooleanOperatorKind::Gt:
            return FloatCmp<T>::gt(lhs, rhs);
    }
    throw std::invalid_argument("invalid BooleanOperatorKind");
}

/**
 * Existential interval comparisons
 */

template<std::floating_point A>
bool apply_existential(BooleanOperatorKind op, const ygg::ClosedInterval<A>& lhs, const ygg::ClosedInterval<A>& rhs)
{
    if (empty(lhs) || empty(rhs))
        return false;

    switch (op)
    {
        case BooleanOperatorKind::Eq:
            return FloatCmp<A>::le(lower(lhs), upper(rhs)) && FloatCmp<A>::ge(upper(lhs), lower(rhs));
        case BooleanOperatorKind::Ne:
        {
            const bool lhs_is_point = FloatCmp<A>::eq(lower(lhs), upper(lhs));
            const bool rhs_is_point = FloatCmp<A>::eq(lower(rhs), upper(rhs));
            return !lhs_is_point || !rhs_is_point || FloatCmp<A>::ne(lower(lhs), lower(rhs));
        }
        case BooleanOperatorKind::Le:
            return FloatCmp<A>::le(lower(lhs), upper(rhs));
        case BooleanOperatorKind::Lt:
            return FloatCmp<A>::lt(lower(lhs), upper(rhs));
        case BooleanOperatorKind::Ge:
            return FloatCmp<A>::ge(upper(lhs), lower(rhs));
        case BooleanOperatorKind::Gt:
            return FloatCmp<A>::gt(upper(lhs), lower(rhs));
    }
    throw std::invalid_argument("invalid BooleanOperatorKind");
}

}

#endif
