// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_POLICIES_CONFIG_HPP_
#define TYR_PLANNING_STATES_STORAGES_POLICIES_CONFIG_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/policies/tags.hpp"

#include <concepts>
#include <type_traits>
#include <urd/tags.hpp>

namespace tyr::planning
{
/// How the build's states of a kind encode their fluent facts and derived atoms (tags.hpp): ground states always densely,
/// lifted ones as CMake's TYR_LIFTED_STATE_ENCODING names.
template<TaskKind Kind>
using StateEncoding = std::conditional_t<std::same_as<Kind, GroundTag>, Dense, TYR_LIFTED_STATE_ENCODING>;

/// The policy the build's states of a kind are stored by: with CMake's TYR_STATE_STRUCTURAL_SHARING as trees, whose nodes
/// have TYR_STATE_TREE_ARITY children, else whole.
template<TaskKind Kind>
using StateStoragePolicy = std::conditional_t<TYR_STATE_STRUCTURAL_SHARING,
                                              Vectors<StateEncoding<Kind>, urd::structural_sharing, urd::tree_arity<TYR_STATE_TREE_ARITY>>,
                                              Vectors<StateEncoding<Kind>>>;
}

#endif
