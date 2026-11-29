// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_POLICIES_TERMINATION_HPP_
#define TYR_DATALOG_POLICIES_TERMINATION_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"

#include <optional>

namespace tyr::datalog
{

class NoTerminationPolicy
{
public:
    NoTerminationPolicy() = default;

    void set_goals(formalism::RuleBodyView<GroundTag>) {}

    [[nodiscard]] bool check(const FactSets&) const noexcept { return false; }

    [[nodiscard]] bool should_terminate(const FactSets&) const noexcept { return false; }

    template<TaskKind Kind>
    [[nodiscard]] Cost total_cost(const FactSets&, const PredicateAnnotations<Kind>&) const noexcept
    { return static_cast<Cost>(0); }

    void reset() noexcept {}

    void clear() noexcept {}
};

template<typename AggregationFunction>
class TerminationPolicy
{
public:
    TerminationPolicy() = default;

    void set_goals(formalism::RuleBodyView<GroundTag> goals_);

    [[nodiscard]] bool check(const FactSets& fact_sets) const;
    [[nodiscard]] bool should_terminate(const FactSets& fact_sets) const;

    void set_early_termination(bool value) noexcept { early_termination = value; }

    template<TaskKind Kind>
    [[nodiscard]] Cost total_cost(const FactSets& fact_sets, const PredicateAnnotations<Kind>& annotations) const;

    [[nodiscard]] const auto& goal() const noexcept { return goals; }

    void reset() noexcept;

    void clear() noexcept;

private:
    std::optional<formalism::RuleBodyView<GroundTag>> goals;
    AggregationFunction agg;
    bool early_termination { true };
};

}

#endif
