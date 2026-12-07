// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only
// The repository's lifted effects, actions and axioms of every environment (and their outcomes and choices), and the rows of actions and axioms: their keys,
// their builders' types (checkouts, scratch records) and interning. A group of families that share what interning instantiates (brokkr's template rule T5),
// chosen by hand (src/formalism/repository.cpp lists the groups).

#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/repository_instantiations.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/keyed_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers): the numbers are what these assertions check
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConditionalEffect<tyr::LiftedTag>>::value == 48,
              "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConjunctiveEffect<tyr::LiftedTag>>::value == 50,
              "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ActionVariant<tyr::LiftedTag>>::value == 54,
              "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::Axiom<tyr::LiftedTag>>::value == 56,
              "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::OutcomeTypes<tyr::LiftedTag>>>::value == 58,
              "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ChoiceTypes<tyr::LiftedTag>>>::value == 64,
              "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::DurativeActionTypes<tyr::LiftedTag>>>::value
                  == 72,
              "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ActionTypes<tyr::LiftedTag>>>::value == 80,
              "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ProblemTypes>>::value == 88,
              "repository_actions_lifted.cpp: a family moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 48, 49)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 48, 49)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 48, 49)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 48, 49)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 50, 51)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 50, 51)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 50, 51)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 50, 51)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 54, 55)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 54, 55)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 54, 55)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 54, 55)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 56, 57)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 56, 57)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 56, 57)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 56, 57)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 58, 61)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 58, 61)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 58, 61)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 58, 61)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 64, 68)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 64, 68)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 64, 68)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 64, 68)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 72, 76)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 72, 76)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 72, 76)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 72, 76)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 80, 84)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 80, 84)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 80, 84)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 80, 84)
static_assert(boost::mp11::mp_find<tyr::formalism::Builder::Types, ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>>::value == 108,
              "repository_actions_lifted.cpp: the rows moved");
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 108, 110)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 108, 110)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 108, 110)
// Interning and finding a lifted action binding being built, as a transition's label holds it (an ActionRowBuilderView).
YGG_FORMALISM_VIEW_INTERNING_OF(, tyr::formalism::Builder, ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>)
YGG_FORMALISM_VIEW_FINDING_OF(, tyr::formalism::Builder, ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>)
