// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The repository's symbols of one family group, the Datalog records and the rows of rules: their keys, their builders' types (checkouts, scratch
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

static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::DatalogTypes>>::value == 146, "repository_datalog.cpp: its first family moved");
static_assert(boost::mp11::mp_size<tyr::formalism::Builder::Types>::value == 163, "repository_datalog.cpp: the builder's types moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 146, 151)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 146, 151)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 146, 151)
static_assert(boost::mp11::mp_find<tyr::formalism::Builder::Types, ygg::Row<tyr::formalism::Rule<tyr::LiftedTag>>>::value == 162, "repository_datalog.cpp: the rows moved");
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 162, 163)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 162, 163)
