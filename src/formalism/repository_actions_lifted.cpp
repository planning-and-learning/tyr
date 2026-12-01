// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only
// The repository's lifted effects, actions and axioms of every environment (and their outcomes and choices), and the rows of actions and axioms: their keys, their builders' types (checkouts, scratch records) and interning. A group of families that share what interning
// instantiates (brokkr's template rule T5), chosen by hand (src/formalism/repository.cpp lists the groups).

#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/built_insert_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConditionalEffect<tyr::LiftedTag>>::value == 45, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConjunctiveEffect<tyr::LiftedTag>>::value == 47, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ActionVariant<tyr::LiftedTag>>::value == 52, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::Axiom<tyr::LiftedTag>>::value == 54, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::OutcomeTypes<tyr::LiftedTag>>>::value == 56, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ChoiceTypes<tyr::LiftedTag>>>::value == 62, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::DurativeActionTypes<tyr::LiftedTag>>>::value == 70, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ActionTypes<tyr::LiftedTag>>>::value == 78, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::StateConstraint<tyr::LiftedTag>>::value == 86, "repository_actions_lifted.cpp: a family moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 45, 46)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 45, 46)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 45, 46)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 47, 48)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 47, 48)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 47, 48)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 52, 53)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 52, 53)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 52, 53)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 54, 55)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 54, 55)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 54, 55)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 56, 59)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 56, 59)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 56, 59)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 62, 66)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 62, 66)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 62, 66)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 70, 74)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 70, 74)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 70, 74)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 78, 82)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 78, 82)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 78, 82)
static_assert(boost::mp11::mp_find<tyr::formalism::Builder::Types, ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>>::value == 160, "repository_actions_lifted.cpp: the rows moved");
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 160, 162)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 160, 162)
TYR_FORMALISM_BINDING_VIEW_INSERT()
