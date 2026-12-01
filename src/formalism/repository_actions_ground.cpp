// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only
// The repository's ground effects, actions and axioms of every environment (and their outcomes and choices), the timed literals, preferences and initial outcomes: their keys, their builders' types (checkouts, scratch records) and interning. A group of families that share what interning
// instantiates (brokkr's template rule T5), chosen by hand (src/formalism/repository.cpp lists the groups).

#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/built_insert_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConditionalEffect<tyr::GroundTag>>::value == 46, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConjunctiveEffect<tyr::GroundTag>>::value == 48, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::TimedLiteral>::value == 49, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ActionVariant<tyr::GroundTag>>::value == 53, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::Axiom<tyr::GroundTag>>::value == 55, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::OutcomeTypes<tyr::GroundTag>>>::value == 59, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ChoiceTypes<tyr::GroundTag>>>::value == 66, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::DurativeActionTypes<tyr::GroundTag>>>::value == 74, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ActionTypes<tyr::GroundTag>>>::value == 82, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::StateConstraint<tyr::LiftedTag>>::value == 86, "repository_actions_ground.cpp: a family moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 46, 47)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 46, 47)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 46, 47)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 48, 52)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 48, 52)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 48, 52)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 53, 54)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 53, 54)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 53, 54)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 55, 56)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 55, 56)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 55, 56)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 59, 62)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 59, 62)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 59, 62)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 66, 70)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 66, 70)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 66, 70)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 74, 78)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 74, 78)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 74, 78)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 82, 86)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 82, 86)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 82, 86)
