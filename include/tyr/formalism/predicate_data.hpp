// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PREDICATE_DATA_HPP_
#define TYR_FORMALISM_PREDICATE_DATA_HPP_

#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

template<::tyr::formalism::FactKind T>
struct data<::tyr::formalism::Predicate<T>>
{
    urd::key<::tyr::formalism::Predicate<T>> index;
    urd::flat_string name;
    ygg::uint_t arity = 0;

    data() = default;

    data(urd::flat_string name_, ygg::uint_t arity_) : index(), name(std::move(name_)), arity(arity_) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"name", &data::name>, urd::field<"arity", &data::arity>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Predicate<T>> key() const noexcept { return urd::key<::tyr::formalism::Predicate<T>>(index); }
};

}

#endif
