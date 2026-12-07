// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// The writers, comparisons and hashes kept out of line (urd::out_of_line: declarations.hpp) for the builders of
// tyr::planning::match_tree::Repository<tyr::formalism::ActionVariant<tyr::GroundTag>>,
// tyr::planning::match_tree::Repository<tyr::formalism::Axiom<tyr::GroundTag>>, instantiated in tyr's planning/formatter.cpp: included by every source that
// defines such writers and writes these builders, so that it calls them instead of instantiating them once more (brokkr's template rules T3, T16).
#include "tyr/planning/successors/ground/match_tree/repository.hpp"

#include <urd/out_of_line_instantiations.hpp>

URD_OUT_OF_LINE_EXTERN(tyr::planning::match_tree::Repository<tyr::formalism::ActionVariant<tyr::GroundTag>>, 5)
URD_OUT_OF_LINE_EXTERN(tyr::planning::match_tree::Repository<tyr::formalism::Axiom<tyr::GroundTag>>, 5)
