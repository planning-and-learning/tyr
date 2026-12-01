// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The repository's symbols of one family group, the core records, predicates, atoms, literals, functions, function terms and their values, and the rows of predicates and functions: their keys, their builders' types (checkouts, scratch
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

static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::Variable>::value == 0, "repository_terms.cpp: its first family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::UnaryOperator<tyr::LiftedTag, tyr::formalism::ArithmeticOperatorKind>>::value == 33, "repository_terms.cpp: the next family moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 0, 33)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 0, 33)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 0, 33)
static_assert(boost::mp11::mp_find<tyr::formalism::Builder::Types, ygg::Row<tyr::formalism::Predicate<tyr::formalism::StaticTag>>>::value == 153, "repository_terms.cpp: the rows moved");
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 153, 160)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 153, 160)
