// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STATE_REPOSITORY_INSTANTIATIONS_HPP_
#define TYR_PLANNING_STATES_STATE_REPOSITORY_INSTANTIATIONS_HPP_

// The entry points interning a builder of each of the repository's builder types goes through (yggdrasil's
// keyed_instantiations.hpp, YGG_FORMALISM_INTERNING_ENTRIES): included by the source that instantiates the repository's
// interning (src/planning/states/state_repository.cpp), before its explicit instantiations, which define them
// (YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS). Interning a builder then calls its children's entry points, as every
// repository's does (brokkr's template rule T21).

#include "tyr/planning/states/state_repository.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/keyed_instantiations.hpp>

// NOLINTNEXTLINE(cppcoreguidelines-avoid-magic-numbers): the position is what the assertion checks
static_assert(boost::mp11::mp_find<tyr::planning::StateRepositoryBuilderStorage<tyr::GroundTag>::Types, tyr::planning::TemporalNetworkRow>::value == 21,
              "tyr/planning/states/state_repository_instantiations.hpp: the temporal network row moved");
// A state's temporal network row, interned into the symbols the state repository nests, through its builder storage.
YGG_FORMALISM_INTERNING_ENTRIES_IN(tyr::planning::StateSymbolRepository, tyr::planning::StateRepositoryBuilderStorage<tyr::GroundTag>, 21, 22)

YGG_FORMALISM_INTERNING_ENTRIES_IN(tyr::planning::StateSymbolRepository, tyr::planning::StateRepositoryBuilderStorage<tyr::LiftedTag>, 21, 22)

#endif
