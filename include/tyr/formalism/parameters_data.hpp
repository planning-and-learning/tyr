// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PARAMETERS_DATA_HPP_
#define TYR_FORMALISM_PARAMETERS_DATA_HPP_

#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{

/// The variables of a scope, by parameter index: those of an action, an axiom or a rule, a conditional effect's after its
/// action's. The lifted atoms and function terms of a scope share it, and name each parameter by it.
template<>
struct data<::tyr::formalism::Parameters>
{
    urd::key<::tyr::formalism::Parameters> index;
    urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables;

    data() = default;

    data(urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables_) : index(), variables(std::move(variables_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"variables", &data::variables>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Parameters> key() const noexcept { return urd::key<::tyr::formalism::Parameters>(index); }
};

}

#endif
