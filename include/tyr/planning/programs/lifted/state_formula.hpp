// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_PROGRAMS_LIFTED_STATE_FORMULA_HPP_
#define TYR_PLANNING_PROGRAMS_LIFTED_STATE_FORMULA_HPP_

#include "tyr/datalog/lifted/program.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/monitor_view.hpp"

#include <cstdint>
#include <span>
#include <urd/elements/index.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/store.hpp>
#include <vector>

namespace tyr::planning
{

/// The state formulas of a task's lifted monitors as a Datalog program, as ApplicableActionProgram makes one of its
/// actions' and conditional effects' conditions: a rule per state formula of a monitor with a quantifier prefix, its body
/// the formula's condition, its head a predicate of its own over the monitor's free variables and prefix slots the
/// condition reads. Its head atoms in a state are the bindings for which the state formula holds: the monitor's
/// candidates (the bindings tracked on their own).
class StateFormulaProgram
{
public:
    /// The monitor of a rule and the positions its head reads (free variables first, then prefix slots).
    struct Candidate
    {
        urd::index<formalism::Monitor<LiftedTag>> monitor;
        std::vector<std::uint32_t> positions;
    };

    /// The candidate of each rule, by its head predicate.
    using Candidates = urd::Store<urd::map<urd::index<formalism::Predicate<formalism::DerivedTag>>, Candidate>>;

    StateFormulaProgram(const formalism::PlanningTask<LiftedTag>& task, std::span<const formalism::MonitorView<LiftedTag>> monitors);

    [[nodiscard]] const Candidates& candidates() const noexcept;
    datalog::Program<LiftedTag>& datalog_program() noexcept;
    [[nodiscard]] const datalog::Program<LiftedTag>& datalog_program() const noexcept;

private:
    Candidates m_candidates;
    datalog::Program<LiftedTag> m_datalog_program;
};

}

#endif
