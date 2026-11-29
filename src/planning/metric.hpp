// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_METRIC_HPP_
#define TYR_SRC_PLANNING_METRIC_HPP_

#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <cmath>
#include <stdexcept>
#include <urd/elements/flat.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
ygg::float_t
evaluate_metric(std::optional<formalism::MetricView> metric,
                std::optional<urd::index_view<formalism::FunctionTermValue<GroundTag, formalism::AuxiliaryTag>, formalism::Repository>> auxiliary_fterm_value,
                const StateContext<Kind>& state_context)
{
    if (auxiliary_fterm_value)
        return auxiliary_fterm_value.value().value();

    const auto value = metric ? evaluate(metric.value().fexpr(), state_context) : 0.;

    return ygg::FloatTolerance<ygg::float_t>::canonicalize(value);
}

template<TaskKind Kind>
ygg::float_t
evaluate_successor_metric(const StateRepository<Kind>& repository, const urd::builder<State<Kind>, StateRepository<Kind>>& state, ygg::float_t auxiliary_value)
{
    const auto& task = *repository.task();
    auto context = StateContext<Kind> { repository, state, auxiliary_value };
    if (const auto metric = task.task().metric())
        context.auxiliary_value() = evaluate(metric.value().fexpr(), context);
    else
        ++context.auxiliary_value();  // Assume unit cost if no metric is given.

    const auto result = ygg::FloatTolerance<ygg::float_t>::canonicalize(context.auxiliary_value());
    if (!std::isfinite(result))
        throw std::runtime_error("Successor metric value is not finite.");
    return result;
}

}

#endif
