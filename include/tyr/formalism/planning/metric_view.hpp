// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_METRIC_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_METRIC_VIEW_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/expression_fold.hpp"
#include "tyr/formalism/planning/metric_data.hpp"

#include <concepts>
#include <fmt/base.h>
#include <urd/elements/concepts.hpp>
#include <urd/elements/view.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::Metric, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto optimization_direction() const noexcept { return self().template member<&urd::record_of<V>::optimization_direction>(); }

    auto fexpr() const noexcept { return self().template member<&urd::record_of<V>::fexpr>(); }

    /// Whether its expression reads an accumulator (total-cost, total-time): a value of the path to a state. A record's
    /// (its expression's parts are views of theirs, which fold reads).
    [[nodiscard]] bool reads_accumulators() const
        requires urd::Record<urd::record_of<V>>
    {
        auto reads = false;
        ::tyr::formalism::for_each_leaf(fexpr(),
                                        [&]<typename Leaf>(const Leaf&)
                                        {
                                            reads = reads
                                                    || std::same_as<Leaf, ::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>>
                                                    || std::same_as<Leaf, ::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::TotalTimeTag>>;
                                        });
        return reads;
    }

    /// Whether it is an accumulator alone: exactly total-cost or total-time. A record's, as reads_accumulators.
    [[nodiscard]] bool is_accumulator() const
        requires urd::Record<urd::record_of<V>>
    {
        const auto expression = fexpr();
        return std::holds_alternative<::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>>(expression)
               || std::holds_alternative<::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::TotalTimeTag>>(expression);
    }

    static constexpr auto functions() noexcept
    {
        // reads_accumulators() and is_accumulator(), where it has them (a record's view).
        if constexpr (urd::Record<urd::record_of<V>>)
            return urd::Functions<urd::function<"reads_accumulators", &view_mixin::reads_accumulators>,
                                  urd::function<"is_accumulator", &view_mixin::is_accumulator>> {};
        else
            return urd::Functions<> {};
    }
};
}  // namespace urd

/// A metric: (:metric minimize expression).
template<>
struct fmt::formatter<urd::index_view<tyr::formalism::Metric, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Metric, tyr::formalism::Repository>& value, fmt::format_context& context) const;
};

namespace tyr::formalism
{
/// A metric's value as a cost to minimize: the value under minimize, its negation under maximize.
[[nodiscard]] inline ygg::float_t normalized_cost(OptimizationDirection direction, ygg::float_t metric) noexcept
{ return direction == OptimizationDirection::Maximize ? -metric : metric; }
}

#endif
