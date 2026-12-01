// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_QUANTIFIED_CONSTRAINT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_QUANTIFIED_CONSTRAINT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// A quantifier of a formula over the state trajectory (forall, exists): its variables over its operand.
template<::tyr::TaskKind T, ::tyr::formalism::QuantifiedConstraintOperator O>
struct data<::tyr::formalism::QuantifiedConstraint<T, O>>
{
    urd::key<::tyr::formalism::QuantifiedConstraint<T, O>> index;
    urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables;
    ::tyr::formalism::Constraint<T> operand;

    data() = default;

    data(urd::flat_vector<urd::index<::tyr::formalism::Variable>> variables_, ::tyr::formalism::Constraint<T> operand_) :
        index(),
        variables(std::move(variables_)),
        operand(std::move(operand_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"variables", &data::variables>, urd::field<"operand", &data::operand>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::QuantifiedConstraint<T, O>> key() const noexcept
    { return urd::key<::tyr::formalism::QuantifiedConstraint<T, O>>(index); }
};

}  // namespace urd

#endif
