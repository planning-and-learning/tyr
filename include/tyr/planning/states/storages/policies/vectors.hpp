// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_VECTORS_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_VECTORS_HPP_

// The pools of the vector state storage policies (TreeVector, Hashset): ground and lifted states' storages as vectors.
// Their contexts first: a storage's key (state_data.hpp, which the pools include) reads its handle from the context's sets.
#include "tyr/planning/states/storages/policies/ground/context.hpp"
#include "tyr/planning/states/storages/policies/ground/vectors.hpp"
#include "tyr/planning/states/storages/policies/lifted/context.hpp"
#include "tyr/planning/states/storages/policies/lifted/vectors.hpp"

#endif
