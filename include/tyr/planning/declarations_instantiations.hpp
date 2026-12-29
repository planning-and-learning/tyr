// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The writers, comparisons and hashes kept out of line (urd::out_of_line: declarations.hpp) for the builders of
// tyr::planning::StateRepository<tyr::GroundTag>, tyr::planning::StateRepository<tyr::LiftedTag>, instantiated in tyr's planning/formatter.cpp: included by
// every source that defines such writers and writes these builders, so that it calls them instead of instantiating them once more (brokkr's template rules T3,
// T16).
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/environments/general/successors/distribution_builder.hpp"
#include "tyr/planning/environments/general/successors/successor_builder.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_builder.hpp"
#include "tyr/planning/environments/successors/outcome_node_builder.hpp"
#include "tyr/planning/environments/successors/successor_builder.hpp"
#include "tyr/planning/nodes/unextended_node_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/storages/atom_storage_builder.hpp"
#include "tyr/planning/states/storages/ground/fact_storage_builder.hpp"
#include "tyr/planning/states/storages/lifted/fact_storage_builder.hpp"
#include "tyr/planning/states/storages/numeric_storage_builder.hpp"
#include "tyr/planning/states/temporal_network_row_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include <urd/out_of_line_instantiations.hpp>

URD_OUT_OF_LINE_EXTERN(tyr::planning::StateRepository<tyr::GroundTag>, 22)
URD_OUT_OF_LINE_EXTERN(tyr::planning::StateRepository<tyr::LiftedTag>, 22)
