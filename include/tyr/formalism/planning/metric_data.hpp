// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_DATA_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::Metric>
{
    urd::key<::tyr::formalism::Metric> index;
    ::tyr::formalism::OptimizationDirection optimization_direction = ::tyr::formalism::OptimizationDirection::Minimize;
    ::tyr::formalism::MetricExpression fexpr;

    data() = default;

    data(::tyr::formalism::OptimizationDirection optimization_direction_, ::tyr::formalism::MetricExpression fexpr_) :
        index(),
        optimization_direction(optimization_direction_),
        fexpr(std::move(fexpr_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"optimization_direction", &data::optimization_direction>, urd::field<"fexpr", &data::fexpr>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Metric> key() const noexcept { return urd::key<::tyr::formalism::Metric>(index); }
};

}

#endif
