// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The repository's symbols of one family group, the domains and tasks, their FDR variables, invariants and conditions: their keys, their builders' types (checkouts, scratch
// records) and interning. A group of families that share what interning instantiates (brokkr's template rule T5),
// chosen by hand (src/formalism/repository.cpp lists the groups).

#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/built_insert_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ProblemTypes>>::value == 138, "repository_tasks.cpp: its first family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::DatalogTypes>>::value == 146, "repository_tasks.cpp: the next family moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 138, 146)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 138, 146)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 138, 146)
