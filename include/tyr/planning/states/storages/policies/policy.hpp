// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_POLICY_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_POLICY_HPP_

// The pools of the state storage policy the build chooses (TYR_STATE_STORAGE_POLICY, its header
// TYR_STATE_STORAGE_POLICY_HEADER), and only those: a state's storage keys are that policy's handles
// (urd::compressed_form, state_storage.hpp).
#include "tyr/planning/states/storages/policies/monitor.hpp"
#include "tyr/planning/states/storages/policies/numeric.hpp"
#include "tyr/planning/states/storages/policies/temporal.hpp"

#include TYR_STATE_STORAGE_POLICY_HEADER

#endif
