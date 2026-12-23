// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_RELATIONAL_DECLARATIONS_HPP_
#define TYR_FORMALISM_RELATIONAL_DECLARATIONS_HPP_

#include <string_view>

/// Relational algebra over yggdrasil's relations.
namespace tyr::formalism::relational
{
struct ProjectionPlan
{
    static constexpr std::string_view name = "ProjectionPlan";
};

struct JoinPlan
{
    static constexpr std::string_view name = "JoinPlan";
};

struct SetPlan
{
    static constexpr std::string_view name = "SetPlan";
};

struct SelectEqualPlan
{
    static constexpr std::string_view name = "SelectEqualPlan";
};

struct SelectValuePlan
{
    static constexpr std::string_view name = "SelectValuePlan";
};
}  // namespace tyr::formalism::relational

#endif
