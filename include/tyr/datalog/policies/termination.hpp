// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_POLICIES_TERMINATION_HPP_
#define TYR_DATALOG_POLICIES_TERMINATION_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"

#include <optional>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::datalog
{

/// Whether `goal` and every fact of `added_goals` hold in `fact_sets`.
[[nodiscard]] bool goals_hold(formalism::RuleBodyView<GroundTag> goal, const AddedGoals& added_goals, const FactSets& fact_sets);

/// Never stops an evaluation: it runs to its fixpoint. It keeps no goals.
class NoTerminationPolicy
{
public:
    NoTerminationPolicy() = default;

    void set_goals(formalism::RuleBodyView<GroundTag>, const AddedGoals&) noexcept {}

    [[nodiscard]] bool should_terminate(const FactSets&) const noexcept { return false; }

    [[nodiscard]] std::optional<formalism::RuleBodyView<GroundTag>> goal() const noexcept { return std::nullopt; }

    [[nodiscard]] const AddedGoals& added_goals() const noexcept { return m_added_goals; }

    void clear() noexcept {}

private:
    AddedGoals m_added_goals;  ///< Empty.
};

/// Stops an evaluation once its goals hold: a rule body's, and the facts the evaluation adds beside it.
class TerminationPolicy
{
public:
    TerminationPolicy() = default;

    /// Its goals until the next set_goals() or clear(): `goal` (positive fluent and derived literals only) and
    /// `added_goals`.
    void set_goals(formalism::RuleBodyView<GroundTag> goal, const AddedGoals& added_goals);

    [[nodiscard]] bool should_terminate(const FactSets& fact_sets) const;

    [[nodiscard]] std::optional<formalism::RuleBodyView<GroundTag>> goal() const noexcept { return m_goal; }

    [[nodiscard]] const AddedGoals& added_goals() const noexcept { return m_added_goals; }

    void clear() noexcept;

private:
    std::optional<formalism::RuleBodyView<GroundTag>> m_goal;
    AddedGoals m_added_goals;
};

}

#endif
