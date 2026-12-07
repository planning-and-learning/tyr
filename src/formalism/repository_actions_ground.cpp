// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only
// The repository's ground effects, actions and axioms of every environment (and their outcomes and choices), the timed literals, preferences and initial
// outcomes: their keys, their builders' types (checkouts, scratch records) and interning. A group of families that share what interning instantiates (brokkr's
// template rule T5), chosen by hand (src/formalism/repository.cpp lists the groups).

#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/repository_instantiations.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/keyed_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers): the numbers are what these assertions check
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConditionalEffect<tyr::GroundTag>>::value == 49,
              "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConjunctiveEffect<tyr::GroundTag>>::value == 51,
              "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::TimedLiteral>::value == 52,
              "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ActionVariant<tyr::GroundTag>>::value == 55,
              "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::Axiom<tyr::GroundTag>>::value == 57,
              "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::OutcomeTypes<tyr::GroundTag>>>::value == 61,
              "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ChoiceTypes<tyr::GroundTag>>>::value == 68,
              "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::DurativeActionTypes<tyr::GroundTag>>>::value
                  == 76,
              "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ActionTypes<tyr::GroundTag>>>::value == 84,
              "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ProblemTypes>>::value == 88,
              "repository_actions_ground.cpp: a family moved");
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers)

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 49, 50)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 49, 50)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 49, 50)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 49, 50)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 51, 54)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 51, 54)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 51, 54)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 51, 54)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 55, 56)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 55, 56)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 55, 56)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 55, 56)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 57, 58)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 57, 58)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 57, 58)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 57, 58)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 61, 64)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 61, 64)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 61, 64)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 61, 64)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 68, 72)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 68, 72)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 68, 72)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 68, 72)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 76, 80)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 76, 80)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 76, 80)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 76, 80)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 84, 88)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 84, 88)
YGG_FORMALISM_INTERNING(, tyr::formalism::Builder, 84, 88)
YGG_FORMALISM_INTERNING_ENTRY_DEFINITIONS(tyr::formalism::Builder, 84, 88)
