// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_RULE_COST_DATA_HPP_
#define TYR_FORMALISM_DATALOG_RULE_COST_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

template<::tyr::TaskKind T>
struct data<::tyr::formalism::RuleCost<T>>
{
    urd::key<::tyr::formalism::RuleCost<T>> index;
    ygg::float_t constant { 0 };
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>>>, urd::flat> terms;

    data() = default;

    data(ygg::float_t constant_, urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTerm<T, ::tyr::formalism::StaticTag>>>, urd::flat> terms_) :
        index(),
        constant(constant_),
        terms(std::move(terms_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"constant", &data::constant>, urd::field<"terms", &data::terms>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::RuleCost<T>> key() const noexcept { return urd::key<::tyr::formalism::RuleCost<T>>(index); }
};

}

#endif
