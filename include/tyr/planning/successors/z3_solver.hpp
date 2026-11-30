// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_Z3_SOLVER_HPP_
#define TYR_PLANNING_SUCCESSORS_Z3_SOLVER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/schedule_program.hpp"

#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <stdexcept>

namespace tyr::planning
{

/// The solver gave no answer (its timeout passed, or nonlinear real arithmetic beyond what it decides): whether a
/// schedule exists is not known. Reported, never taken as either answer.
class SolverUnknown : public std::runtime_error
{
public:
    using std::runtime_error::runtime_error;
};

/// How a Z3Solver checks.
struct Z3SolverOptions
{
    /// How long a check may take before it reports SolverUnknown; none: no limit.
    std::optional<std::chrono::milliseconds> timeout = std::nullopt;
};

/// What a Z3Solver did: how many checks it ran and how long they took together (a check's cost: their quotient).
struct Z3SolverStatistics
{
    std::size_t checks = 0;
    std::chrono::nanoseconds time { 0 };
};

/// Decides schedule programs with Z3 over real arithmetic (nonlinear included): its numbers as exact rationals, its
/// comparisons with tyr's float tolerance, so that it and tyr agree at a bound. One context and solver, reset between
/// checks (Z3's incremental mode, which push and pop select, decides less of nonlinear real arithmetic), made on its first
/// check, its constants (one per timepoint and duration position) made once and reused; an object is one worker's (not
/// thread-safe).
class Z3Solver
{
public:
    explicit Z3Solver(Z3SolverOptions options = {});
    ~Z3Solver();
    Z3Solver(Z3Solver&&) noexcept;
    Z3Solver& operator=(Z3Solver&&) noexcept;
    Z3Solver(const Z3Solver&) = delete;
    Z3Solver& operator=(const Z3Solver&) = delete;

    [[nodiscard]] const Z3SolverOptions& options() const noexcept { return m_options; }

    void set_options(Z3SolverOptions options) noexcept { m_options = options; }

    /// Whether some schedule meets `program`. SolverUnknown where Z3 gives no answer.
    [[nodiscard]] bool satisfiable(const ScheduleProgram& program);

    /// A schedule meeting `program`, from Z3's model; none where none meets it (SolverUnknown as satisfiable()).
    [[nodiscard]] std::optional<ScheduleModel> schedule(const ScheduleProgram& program);

    /// A schedule meeting `program` that minimizes its node `objective` (maximizes where `minimize` is false): where the
    /// program and the objective are linear, Z3's Optimize over them exactly (optimal where it attains a finite optimum);
    /// schedule()'s otherwise, not optimal.
    [[nodiscard]] std::optional<ScheduleModel> optimize(const ScheduleProgram& program, SymbolicNodePosition objective, bool minimize);

    [[nodiscard]] const Z3SolverStatistics& statistics() const noexcept { return m_statistics; }

private:
    struct Impl;

    Impl& impl();

    std::unique_ptr<Impl> m_impl;
    Z3SolverOptions m_options;
    Z3SolverStatistics m_statistics;
};

}

#endif
