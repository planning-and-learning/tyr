// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_DECLARATIONS_HPP_
#define TYR_FORMALISM_DATALOG_DECLARATIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <boost/mp11.hpp>
#include <cista/containers/variant.h>
#include <cista/containers/vector.h>
#include <concepts>
#include <memory>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/builder.hpp>

namespace tyr::formalism
{

/**
 * Declaration-only view aliases.
 *
 * Include repository.hpp before constructing, storing, or accessing views.
 */

using RuleRowView = ygg::RowView<Rule<LiftedTag>, Repository>;

using RuleRowKey = urd::key<Rule<LiftedTag>, ygg::Row<Rule<LiftedTag>>>;

/// The body of a rule of kind T: a lifted rule's shared conjunctive condition, a ground rule's RuleBody.
template<TaskKind T>
using RuleBodyView = std::
    conditional_t<std::same_as<T, GroundTag>, urd::index_view<RuleBody<GroundTag>, Repository>, urd::index_view<ConjunctiveCondition<LiftedTag>, Repository>>;
template<TaskKind T>
using ProgramView = urd::index_view<Program<T>, Repository>;
template<TaskKind T>
using RuleView = urd::index_view<Rule<T>, Repository>;
template<TaskKind T>
using RuleViewList = urd::Store<urd::sequence<RuleView<T>>>;

}

#endif
