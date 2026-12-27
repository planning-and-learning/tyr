// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_GROUND_STATE_LAYOUT_HPP_
#define TYR_PLANNING_STATES_STORAGES_GROUND_STATE_LAYOUT_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"

#include <cstdint>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// Where the fluent FDR values and derived atoms of a ground task's states lie, packed bitwise into ygg::uint_t blocks.
template<>
struct StateLayout<GroundTag>
{
    /// Bit range of a fluent FDR variable's value.
    struct VariableInfo
    {
        ygg::uint_t begin;
        uint8_t offset;
        uint8_t length;
    };

    explicit StateLayout(const Task<GroundTag>& task);

    urd::Sequence<VariableInfo> fluent_infos;
    ygg::uint_t fluent_num_bits;
    ygg::uint_t fluent_num_blocks;
    ygg::uint_t derived_num_bits;
};

}

#endif
