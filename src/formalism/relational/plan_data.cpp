// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/relational/plan_data.hpp"

#include <fmt/format.h>

#if YGG_ENABLE_FMT_FORMATTERS
fmt::format_context::iterator fmt::formatter<tyr::formalism::relational::ColumnSlice>::format(tyr::formalism::relational::ColumnSlice slice,
                                                                                              fmt::format_context& ctx) const
{ return fmt::format_to(ctx.out(), "{}", slice.value); }
#endif
