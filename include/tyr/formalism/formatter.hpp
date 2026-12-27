// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_FORMATTER_HPP_
#define TYR_FORMALISM_FORMATTER_HPP_

#include "tyr/formalism/declarations.hpp"

#include <fmt/base.h>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

#if !YGG_ENABLE_FMT_FORMATTERS
#error "tyr requires yggdrasil's fmt formatters (YGG_ENABLE_FMT_FORMATTERS=1)."
#endif

// tyr's generic formatters. A type that tyr writes otherwise than urd and yggdrasil do declares its fmt::formatter
// beside it (a record's in its view header, PDDL or Datalog), defined in the library: written once there, not in every
// file that prints it. A record held as data (no repository to name its symbols) is written as urd writes a record.

/// A binding of a relation (a predicate's, a function's, an action's): (name values...); an axiom's, which has no name,
/// its values. Defined in src/formalism/formatter.cpp. Every view with a row child includes this header, so that fmt
/// never picks urd's generic record formatter for a row first.
template<typename R>
struct fmt::formatter<ygg::RowView<R, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const ygg::RowView<R, tyr::formalism::Repository>& value, fmt::format_context& context) const;
};

/// What a repository and its parents hold, a line per type of record and of row that they hold any of: how many and their
/// memory.
template<>
struct fmt::formatter<tyr::formalism::Repository, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::formalism::Repository& value, fmt::format_context& context) const;
};

#endif
