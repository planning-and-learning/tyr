// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_REPOSITORY_INSTANTIATIONS_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_REPOSITORY_INSTANTIATIONS_HPP_

// The entry points interning a builder of each of the repository's builder types goes through (yggdrasil's
// keyed_instantiations.hpp, YGG_FORMALISM_INTERNING_ENTRIES): included by the source that instantiates the repository's
// interning (src/planning/successors/ground/match_tree.cpp), before its explicit instantiations, which define them
// (YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS). Interning a builder then calls its children's entry points, as every
// repository's does (brokkr's template rule T21).

#include "tyr/planning/successors/ground/match_tree/repository.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/keyed_instantiations.hpp>

// The number of types the entry points below cover, as the macro takes it.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-magic-numbers)
static_assert(boost::mp11::mp_size<tyr::planning::match_tree::GroundActionBuilder::Types>::value == 5,
              "tyr/planning/successors/ground/match_tree/repository_instantiations.hpp: the builder types changed: declare each one's entry point");
YGG_FORMALISM_INTERNING_ENTRIES(tyr::planning::match_tree::GroundActionBuilder, 0, 5)

// The number of types the entry points below cover, as the macro takes it.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-magic-numbers)
static_assert(boost::mp11::mp_size<tyr::planning::match_tree::GroundAxiomBuilder::Types>::value == 5,
              "tyr/planning/successors/ground/match_tree/repository_instantiations.hpp: the builder types changed: declare each one's entry point");
YGG_FORMALISM_INTERNING_ENTRIES(tyr::planning::match_tree::GroundAxiomBuilder, 0, 5)

#endif
