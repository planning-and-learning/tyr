// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TIMED_LITERAL_DATA_HPP_
#define TYR_FORMALISM_PLANNING_TIMED_LITERAL_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The timed initial literals (PDDL 2.2) of one time: the fluent facts (FDR) they make true (`add_facts`) and false
/// (`del_facts`) then, whatever the plan does. An add of a fact its deletes also name wins, as in PDDL.
template<>
struct data<::tyr::formalism::TimedLiteral>
{
    urd::key<::tyr::formalism::TimedLiteral> index;
    ygg::float_t time = 0;
    urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> add_facts;
    urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> del_facts;

    data() = default;

    data(ygg::float_t time_,
         urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> add_facts_,
         urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> del_facts_) :
        index(),
        time(time_),
        add_facts(std::move(add_facts_)),
        del_facts(std::move(del_facts_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"time", &data::time>, urd::field<"add_facts", &data::add_facts>, urd::field<"del_facts", &data::del_facts>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::TimedLiteral> key() const noexcept { return urd::key<::tyr::formalism::TimedLiteral>(index); }
};

}  // namespace urd

#endif
