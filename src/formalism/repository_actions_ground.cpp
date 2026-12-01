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

static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConditionalEffect<tyr::GroundTag>>::value == 49, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConjunctiveEffect<tyr::GroundTag>>::value == 51, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::TimedLiteral>::value == 52, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ActionVariant<tyr::GroundTag>>::value == 56, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::Axiom<tyr::GroundTag>>::value == 58, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::OutcomeTypes<tyr::GroundTag>>>::value == 62, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ChoiceTypes<tyr::GroundTag>>>::value == 69, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::DurativeActionTypes<tyr::GroundTag>>>::value == 77, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ActionTypes<tyr::GroundTag>>>::value == 85, "repository_actions_ground.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::StateConstraint<tyr::LiftedTag>>::value == 89, "repository_actions_ground.cpp: a family moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 49, 50)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 49, 50)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 49, 50)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 51, 55)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 51, 55)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 51, 55)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 56, 57)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 56, 57)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 56, 57)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 58, 59)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 58, 59)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 58, 59)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 62, 65)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 62, 65)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 62, 65)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 69, 73)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 69, 73)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 69, 73)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 77, 81)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 77, 81)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 77, 81)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 85, 89)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 85, 89)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 85, 89)
