// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_REPOSITORY_INSTANTIATIONS_HPP_
#define TYR_FORMALISM_REPOSITORY_INSTANTIATIONS_HPP_

// The entry points interning a builder of each of the repository's builder types goes through (yggdrasil's
// keyed_instantiations.hpp, YGG_FORMALISM_INTERNING_ENTRIES): included by the sources that instantiate the repository's
// interning (src/formalism/repository_*.cpp), before their explicit instantiations, each of which defines the entry
// points of its own types (YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS). A source then compiles the interning of its own
// types, and calls its children's entry points instead of compiling the interning of every type below its own again
// (brokkr's template rule T21).

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/keyed_instantiations.hpp>

// The number of types the entry points below cover, as the macro takes it.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-magic-numbers)
static_assert(boost::mp11::mp_size<tyr::formalism::Builder::Types>::value == 111,
              "tyr/formalism/repository_instantiations.hpp: the builder types changed: declare each one's entry point");

YGG_FORMALISM_INTERNING_ENTRIES(tyr::formalism::Builder, 0, 111)

#endif
