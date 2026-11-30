// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SYMBOLIC_SOLVER_HPP_
#define TYR_PLANNING_SUCCESSORS_SYMBOLIC_SOLVER_HPP_

#include "tyr/planning/states/timeline_builder.hpp"

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

/// How long a solver's check may take unless set otherwise (SymbolicSolver::set_timeout): 10 s.
inline constexpr std::chrono::milliseconds default_solver_timeout { 10000 };

/// The solver gave no answer (its timeout passed, or nonlinear real arithmetic beyond what it decides): whether the state
/// is consistent is not known. Reported, never taken as either answer.
class SolverUnknown : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// Checks whether some schedule meets a state's temporal network, duration bounds and constraints over durations
/// (nonlinear real arithmetic, Z3). One context and solver per object, reset between checks (Z3's incremental mode, which
/// push and pop select, decides less of nonlinear real arithmetic); an object is one worker's (not thread-safe).
class SymbolicSolver
{
public:
    SymbolicSolver();
    ~SymbolicSolver();
    SymbolicSolver(SymbolicSolver&&) noexcept;
    SymbolicSolver& operator=(SymbolicSolver&&) noexcept;
    SymbolicSolver(const SymbolicSolver&) = delete;
    SymbolicSolver& operator=(const SymbolicSolver&) = delete;

    /// How long a check may take before it reports SolverUnknown.
    [[nodiscard]] std::chrono::milliseconds timeout() const noexcept;

    void set_timeout(std::chrono::milliseconds timeout) noexcept;

    /// Whether some schedule meets `parts` (a state's temporal part whose constraints the stepper folded): its network's
    /// bounds, its open actions' duration bounds, a duration t_end - t_start once its action ended, a divisor nonzero, and
    /// its constraints. SolverUnknown where the solver gives no answer within the timeout.
    [[nodiscard]] bool satisfiable(const TimelineBuilder& parts);

    /// A schedule: each timepoint's time (the origin's 0), each duration variable's value (by its position in
    /// parts.durations), and whether it minimizes the objective it was asked for (true without one).
    struct Model
    {
        std::vector<ygg::float_t> times;
        std::vector<ygg::float_t> durations;
        bool optimal = true;
    };

    /// A schedule meeting `parts` as satisfiable() checks it, from the solver's model; none where no schedule meets it
    /// (SolverUnknown as satisfiable()).
    [[nodiscard]] std::optional<Model> schedule(const TimelineBuilder& parts);

    /// A schedule meeting `parts` that minimizes the node `objective` of parts.nodes (its negation where `minimize` is
    /// false): where the constraints and the objective are linear, Z3's Optimize over them exactly (optimal where it
    /// attains a finite optimum); schedule()'s otherwise, not optimal.
    [[nodiscard]] std::optional<Model> optimize(const TimelineBuilder& parts, SymbolicNodePosition objective, bool minimize);

    /// How many checks it ran and how long they took together (a check's cost: their quotient).
    [[nodiscard]] std::size_t checks() const noexcept;

    [[nodiscard]] std::chrono::nanoseconds check_time() const noexcept;

private:
    struct Impl;

    Impl& impl();

    std::unique_ptr<Impl> m_impl;
    std::chrono::milliseconds m_timeout { default_solver_timeout };
};

}

#endif
