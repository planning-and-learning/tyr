// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The repository's symbols of one family group, the core records, predicates, atoms, literals, functions, function terms and their values, and the rows of
// predicates and functions: their keys, their builders' types (checkouts, scratch records) and interning. A group of families that share what interning
// instantiates (brokkr's template rule T5), chosen by hand (src/formalism/repository.cpp lists the groups).

#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/repository_instantiations.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/keyed_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers): the numbers are what these assertions check
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::Variable>::value == 0,
              "repository_terms.cpp: its first family moved");
static_assert(
    boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::UnaryOperator<tyr::LiftedTag, tyr::formalism::ArithmeticOperatorKind>>::value
        == 33,
    "repository_terms.cpp: the next family moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 0, 33)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 0, 33)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 0, 33)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 0, 33)
static_assert(boost::mp11::mp_find<tyr::formalism::Builder::Types, ygg::Row<tyr::formalism::Predicate<tyr::formalism::StaticTag>>>::value == 101,
              "repository_terms.cpp: the rows moved");
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 101, 108)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 101, 108)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 101, 108)
// Finding a ground atom, a ground function term or a row by its builder (a state's lookups, say).
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, tyr::formalism::Atom<tyr::GroundTag, tyr::formalism::StaticTag>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, tyr::formalism::Atom<tyr::GroundTag, tyr::formalism::FluentTag>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, tyr::formalism::Atom<tyr::GroundTag, tyr::formalism::DerivedTag>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, tyr::formalism::FunctionTerm<tyr::GroundTag, tyr::formalism::StaticTag>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, tyr::formalism::FunctionTerm<tyr::GroundTag, tyr::formalism::FluentTag>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, tyr::formalism::FunctionTerm<tyr::GroundTag, tyr::formalism::TotalCostTag>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, tyr::formalism::FunctionTerm<tyr::GroundTag, tyr::formalism::TotalTimeTag>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, ygg::Row<tyr::formalism::Predicate<tyr::formalism::StaticTag>>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, ygg::Row<tyr::formalism::Predicate<tyr::formalism::FluentTag>>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, ygg::Row<tyr::formalism::Predicate<tyr::formalism::DerivedTag>>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, ygg::Row<tyr::formalism::Function<tyr::formalism::StaticTag>>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, ygg::Row<tyr::formalism::Function<tyr::formalism::FluentTag>>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, ygg::Row<tyr::formalism::Function<tyr::formalism::TotalCostTag>>)
YGG_FORMALISM_FINDING_OF(, tyr::formalism::Builder, ygg::Row<tyr::formalism::Function<tyr::formalism::TotalTimeTag>>)
