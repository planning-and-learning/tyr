// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_MULTI_OPERATOR_DATA_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_MULTI_OPERATOR_DATA_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"

#include <stdexcept>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::MetricMultiOperator>
{
    urd::key<::tyr::formalism::MetricMultiOperator> index;
    ::tyr::formalism::ArithmeticOperatorKind operation = ::tyr::formalism::ArithmeticOperatorKind::Add;
    urd::Store<urd::sequence<::tyr::formalism::MetricExpression>, urd::flat> operands;

    data() = default;

    data(::tyr::formalism::ArithmeticOperatorKind operation_, urd::Store<urd::sequence<::tyr::formalism::MetricExpression>, urd::flat> operands_) :
        index(),
        operation(operation_),
        operands(std::move(operands_))
    {
        if (!::tyr::formalism::is_multi(operation))
            throw std::invalid_argument("a metric's multi operator must be Add or Mul");
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"operation", &data::operation>, urd::field<"operands", &data::operands, urd::sorted>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::MetricMultiOperator> key() const noexcept { return urd::key<::tyr::formalism::MetricMultiOperator>(index); }
};

}

#endif
