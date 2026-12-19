// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_RULE_COST_BUILDER_HPP_
#define TYR_FORMALISM_DATALOG_RULE_COST_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/rule_cost_data.hpp"
#include "tyr/formalism/datalog/rule_cost_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_builder.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of RuleCost: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, typename C>
struct builder<::tyr::formalism::RuleCost<T>, C>
{
    urd::key<::tyr::formalism::RuleCost<T>> index;
    ygg::float_t constant {};
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>, C>>> terms;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"constant", &builder::constant>, urd::field<"terms", &builder::terms>> {}; }
};

}  // namespace urd

#endif
