// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_VARIABLE_DATA_HPP_
#define TYR_FORMALISM_VARIABLE_DATA_HPP_

#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::Variable>
{
    urd::key<::tyr::formalism::Variable> index;
    urd::flat_string name;

    data() = default;

    data(urd::flat_string name_) : index(), name(std::move(name_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"name", &data::name>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Variable> key() const noexcept { return urd::key<::tyr::formalism::Variable>(index); }
};

}

#endif
