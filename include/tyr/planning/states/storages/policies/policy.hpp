// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_POLICY_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_POLICY_HPP_

// The pools the build stores states in, and only those: a state's storage keys are their handles (urd::compressed_form,
// state_storage.hpp). Lifted states' are those of their encoding (TYR_LIFTED_STATE_ENCODING), in
// TYR_LIFTED_STATE_POOLS_HEADER.
// clang-format off
// The contexts first: a storage's key (unextended_state_data.hpp, which the pools include) reads its handle from the context's sets.
#include "tyr/planning/states/storages/policies/ground/context.hpp"
#include "tyr/planning/states/storages/policies/lifted/context.hpp"
#include "tyr/planning/states/storages/policies/numeric.hpp"
#include "tyr/planning/states/storages/policies/ground/vectors.hpp"
#include TYR_LIFTED_STATE_POOLS_HEADER
// clang-format on

#endif
