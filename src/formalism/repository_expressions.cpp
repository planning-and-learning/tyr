// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The repository's symbols of one family group, the arithmetic and Boolean expressions and the numeric effects: their keys, their builders' types (checkouts,
// scratch records) and interning. A group of families that share what interning instantiates (brokkr's template rule T5), chosen by hand
// (src/formalism/repository.cpp lists the groups).

#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/repository_instantiations.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/keyed_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers): the numbers are what these assertions check
static_assert(
    boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::UnaryOperator<tyr::LiftedTag, tyr::formalism::ArithmeticOperatorKind>>::value
        == 33,
    "repository_expressions.cpp: its first family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConditionalEffect<tyr::LiftedTag>>::value == 48,
              "repository_expressions.cpp: the next family moved");
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers)

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 33, 48)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 33, 48)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 33, 48)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 33, 48)
