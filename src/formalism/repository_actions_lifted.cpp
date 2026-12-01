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

static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConditionalEffect<tyr::LiftedTag>>::value == 48, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ConjunctiveEffect<tyr::LiftedTag>>::value == 50, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::ActionVariant<tyr::LiftedTag>>::value == 55, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::Axiom<tyr::LiftedTag>>::value == 57, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::OutcomeTypes<tyr::LiftedTag>>>::value == 59, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ChoiceTypes<tyr::LiftedTag>>>::value == 65, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::DurativeActionTypes<tyr::LiftedTag>>>::value == 73, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, boost::mp11::mp_front<tyr::formalism::ActionTypes<tyr::LiftedTag>>>::value == 81, "repository_actions_lifted.cpp: a family moved");
static_assert(boost::mp11::mp_find<tyr::formalism::Repository::SymbolTypes, tyr::formalism::StateConstraint<tyr::LiftedTag>>::value == 89, "repository_actions_lifted.cpp: a family moved");

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 48, 49)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 48, 49)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 48, 49)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 50, 51)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 50, 51)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 50, 51)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 55, 56)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 55, 56)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 55, 56)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 57, 58)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 57, 58)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 57, 58)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 59, 62)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 59, 62)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 59, 62)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 65, 69)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 65, 69)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 65, 69)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 73, 77)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 73, 77)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 73, 77)
YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 81, 85)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 81, 85)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 81, 85)
static_assert(boost::mp11::mp_find<tyr::formalism::Builder::Types, ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>>::value == 163, "repository_actions_lifted.cpp: the rows moved");
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 163, 165)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 163, 165)
TYR_FORMALISM_BINDING_VIEW_INSERT()
