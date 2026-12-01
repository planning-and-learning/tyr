// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only
// The repository's lifted constraints and monitors: their keys, their builders' types (checkouts, scratch records) and interning. A group of families that share what interning
// instantiates (brokkr's template rule T5), chosen by hand (src/formalism/repository.cpp lists the groups).

#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/built_insert_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ConstraintTypes<tyr::LiftedTag>>>::value == 86, "repository_constraints_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ConstraintTypes<tyr::GroundTag>>>::value == 113, "repository_constraints_lifted.cpp: a family moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 86, 113)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 86, 113)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 86, 113)
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::Monitor<tyr::LiftedTag>>::value == 151, "repository_constraints_lifted.cpp: the monitors moved");
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 151, 152)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 151, 152)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 151, 152)
