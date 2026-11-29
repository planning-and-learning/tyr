// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DECLARATIONS_HPP_
#define TYR_DECLARATIONS_HPP_

#include <concepts>
#include <cstdint>

namespace tyr
{

struct GroundTag
{
    static constexpr auto name = "Ground";
};

struct LiftedTag
{
    static constexpr auto name = "Lifted";
};

template<typename Tag>
concept TaskKind = std::same_as<Tag, GroundTag> || std::same_as<Tag, LiftedTag>;

enum class CostMode : std::uint8_t
{
    UNIT,
    GENERAL
};

}

#endif
