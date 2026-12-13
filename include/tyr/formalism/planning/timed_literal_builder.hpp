// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TIMED_LITERAL_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_TIMED_LITERAL_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_builder.hpp"
#include "tyr/formalism/planning/timed_literal_data.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of TimedLiteral: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::TimedLiteral, C>
{
    urd::key<::tyr::formalism::TimedLiteral> index;
    ygg::float_t time {};
    urd::Store<urd::sequence<urd::builder<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>, C>>> add_facts;
    urd::Store<urd::sequence<urd::builder<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>, C>>> del_facts;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"time", &builder::time>, urd::field<"add_facts", &builder::add_facts>, urd::field<"del_facts", &builder::del_facts>> {}; }
};

}  // namespace urd

#endif
