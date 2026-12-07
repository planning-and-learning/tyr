/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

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

/// How the relaxed planning graph program splits its action rules (lifted tasks only). A bool selects the plain splitting.
struct SplitOptions
{
    bool split = true;         ///< Project away the variables that no head of an action rule uses.
    bool head_groups = false;  ///< Split an action rule into one rule per group of heads with the same parameters.
    bool quotient = true;      ///< FF over head groups: count an action that adds an atom at its cost once.

    SplitOptions(bool split_ = true) : split(split_) {}  // NOLINT(google-explicit-constructor): a bool selects the plain splitting.
};

}

#endif
