// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/z3_solver.hpp"

#include "tyr/formalism/enums.hpp"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <z3++.h>

namespace tyr::planning
{

struct Z3Solver::Impl
{
    /// A program's terms in Z3: each timepoint's time, each duration's value (an ended one's: its end's time minus its
    /// start's), and each node's expression. Refilled by each check, its buffers kept.
    struct Terms
    {
        std::vector<z3::expr> timepoints;
        std::vector<z3::expr> durations;
        std::vector<z3::expr> nodes;

        void clear()
        {
            timepoints.clear();
            durations.clear();
            nodes.clear();
        }
    };

    z3::context context;
    z3::solver solver;
    Terms terms;
    /// The constants of the timepoints and of the open durations by their positions, made once (a solver reset keeps
    /// them meaningful: each check asserts their constraints anew).
    std::vector<z3::expr> timepoint_constants;
    std::vector<z3::expr> duration_constants;

    Impl() : solver(context) {}

    /// The constant at `position` of `constants`, made with `prefix` where it is not yet.
    z3::expr constant(std::vector<z3::expr>& constants, std::size_t position, const char* prefix)
    {
        while (constants.size() <= position)
            constants.push_back(z3::expr(context, Z3_mk_fresh_const(context, prefix, context.real_sort())));
        return constants[position];
    }

    /// An arithmetic operation on two expressions. A division asserts its divisor nonzero into `sink` (PDDL: a division
    /// by zero is undefined, so no schedule divides by zero).
    template<typename Sink>
    z3::expr operation(Sink& sink, formalism::ArithmeticOperatorKind operation, const z3::expr& left, const z3::expr& right)
    {
        switch (operation)
        {
            case formalism::ArithmeticOperatorKind::Add:
                return left + right;
            case formalism::ArithmeticOperatorKind::Sub:
                return left - right;
            case formalism::ArithmeticOperatorKind::Mul:
                return left * right;
            case formalism::ArithmeticOperatorKind::Div:
                sink.add(right != context.real_val(0));
                return left / right;
        }
        throw std::logic_error("Z3Solver: unknown arithmetic operation.");
    }

    /// 2^k as Z3's exact rational: a product of 64-bit numerals (2^62 each, then the rest), folded into one.
    z3::expr power_of_two(int k)
    {
        constexpr auto chunk = 62;
        auto power = context.real_val(std::uint64_t { 1 } << static_cast<unsigned>(k % chunk));
        for (auto i = 0; i < k / chunk; ++i)
            power = power * context.real_val(std::uint64_t { 1 } << chunk);
        return power;
    }

    /// A number as Z3's exact rational: a double is m * 2^e, its integer significand m without trailing zero bits.
    z3::expr number(ygg::float_t value)
    {
        if (!std::isfinite(value))
            throw std::invalid_argument("Z3Solver: a constraint with a number that is not finite.");
        if (value == 0)
            return context.real_val(0);
        auto exponent = 0;
        const auto fraction = std::frexp(static_cast<double>(value), &exponent);
        constexpr auto significand_bits = std::numeric_limits<double>::digits;
        auto mantissa = static_cast<std::int64_t>(std::ldexp(fraction, significand_bits));
        exponent -= significand_bits;
        while (mantissa % 2 == 0)
        {
            mantissa /= 2;
            ++exponent;
        }
        const auto significand = context.real_val(mantissa);
        const auto exact = exponent >= 0 ? significand * power_of_two(exponent) : significand / power_of_two(-exponent);
        return exact.simplify();
    }

    /// Z3's |x|, and the larger of two.
    static z3::expr absolute(const z3::expr& x) { return z3::ite(x >= 0, x, -x); }

    static z3::expr larger(const z3::expr& a, const z3::expr& b) { return z3::ite(a >= b, a, b); }

    /// tyr's tolerance of a comparison of a and b (ygg::FloatTolerance: the larger of its absolute epsilon and its
    /// relative one times the larger magnitude), so that the solver and tyr's comparisons (FloatCmp) agree at a bound.
    z3::expr tolerance(const z3::expr& a, const z3::expr& b)
    {
        using Tolerance = ygg::FloatTolerance<ygg::float_t>;
        return larger(number(Tolerance::abs_epsilon), number(Tolerance::rel_epsilon) * larger(absolute(a), absolute(b)));
    }

    /// A comparison as tyr decides it (formalism::FloatCmp): equal within the tolerance, a non-strict bound relaxed by
    /// it, a strict one tightened by it. Exact (no tolerance) where `tolerant` is false.
    z3::expr compare(formalism::BooleanOperatorKind comparator, const z3::expr& left, const z3::expr& right, bool tolerant)
    {
        const auto slack = tolerant ? tolerance(left, right) : context.real_val(0);
        switch (comparator)
        {
            case formalism::BooleanOperatorKind::Eq:
                return absolute(left - right) <= slack;
            case formalism::BooleanOperatorKind::Ne:
                return absolute(left - right) > slack;
            case formalism::BooleanOperatorKind::Le:
                return left <= right + slack;
            case formalism::BooleanOperatorKind::Lt:
                return left < right - slack;
            case formalism::BooleanOperatorKind::Ge:
                return left + slack >= right;
            case formalism::BooleanOperatorKind::Gt:
                return left > right + slack;
        }
        throw std::logic_error("Z3Solver: unknown comparator.");
    }

    /// A bound of the network, as the network decides it (TemporalNetwork: its tolerance at the bound's value; none where
    /// `tolerant` is false).
    z3::expr bound(const z3::expr& difference, TemporalBound value, bool tolerant)
    {
        const auto slack = tolerant ? number(ygg::FloatTolerance<ygg::float_t>::tolerance(value.value, 0)) : context.real_val(0);
        return value.strict ? difference < number(value.value) - slack : difference <= number(value.value) + slack;
    }

    /// Adds `program` to `sink` (a solver, or an optimize), as tyr decides it where `tolerant`: its terms (`terms`).
    template<typename Sink>
    const Terms& translate(const ScheduleProgram& program, Sink& sink, bool tolerant)
    {
        terms.clear();
        for (std::uint32_t i = 0; i < program.timepoints; ++i)
            terms.timepoints.push_back(constant(timepoint_constants, i, "t"));
        sink.add(terms.timepoints.front() == context.real_val(0));
        for (const auto& difference : program.differences)
            sink.add(bound(terms.timepoints[difference.to.value] - terms.timepoints[difference.from.value], difference.bound, tolerant));
        for (std::size_t k = 0; k < program.durations.size(); ++k)
        {
            const auto& duration = program.durations[k];
            if (duration.end != open_end)
            {
                terms.durations.push_back(terms.timepoints[duration.end.value] - terms.timepoints[duration.start.value]);
                continue;
            }
            const auto variable = constant(duration_constants, k, "d");
            sink.add(variable >= context.real_val(0));
            sink.add(bound(-variable, TemporalBound { -duration.min.value, duration.min.strict }, tolerant));
            if (duration.max.value != temporal_infinity)
                sink.add(bound(variable, duration.max, tolerant));
            terms.durations.push_back(variable);
        }
        auto& nodes = terms.nodes;
        // The nodes bottom-up (each after its operands): each node's expression once.
        for (const auto& node : program.nodes)
            nodes.push_back(std::visit(
                [&]<typename Node>(const Node& part) -> z3::expr
                {
                    if constexpr (std::same_as<Node, SymbolicNumber>)
                        return number(part.value);
                    else if constexpr (std::same_as<Node, SymbolicDuration>)
                        return terms.durations[part.position.value];
                    else
                        return operation(sink, part.operation, nodes[part.left.value], nodes[part.right.value]);
                },
                static_cast<const SymbolicNode&>(node)));
        for (const auto& constraint : program.constraints)
            sink.add(compare(constraint.comparator, nodes[constraint.left.value], nodes[constraint.right.value], tolerant));
        return terms;
    }

    /// Z3's parameters of `options`: its timeout where it has one.
    z3::params parameters(const Z3SolverOptions& options)
    {
        auto result = z3::params(context);
        if (options.timeout.has_value())
            result.set("timeout", static_cast<unsigned>(options.timeout->count()));
        return result;
    }

    /// The solver, reset, its parameters set.
    z3::solver& fresh_solver(const Z3SolverOptions& options)
    {
        solver.reset();
        solver.set(parameters(options));
        return solver;
    }

    /// The answer of `result`: whether some schedule meets what is asserted; SolverUnknown without one (`reason`).
    static bool answer(z3::check_result result,
                       std::chrono::steady_clock::time_point begin,
                       const std::string& reason,
                       const Z3SolverOptions& options,
                       Z3SolverStatistics& statistics)
    {
        count(begin, statistics);
        if (result == z3::sat)
            return true;
        if (result == z3::unsat)
            return false;
        const auto limit = options.timeout.has_value() ? fmt::format("timeout {} ms", options.timeout->count()) : std::string("no timeout");
        throw SolverUnknown(fmt::format("Z3Solver: no answer whether a schedule meets the program ({}; {}: Z3SolverOptions::timeout).", reason, limit));
    }

    /// A model's value of `expression` as a number (a rational, or an algebraic number: a root of a nonlinear
    /// constraint, by its decimal expansion).
    [[nodiscard]] ygg::float_t value_of(const z3::model& model, const z3::expr& expression) const
    {
        const auto value = model.eval(expression, true);
        if (!value.is_algebraic())
            return static_cast<ygg::float_t>(value.as_double());
        // An algebraic number by its decimal expansion: as many digits as a double round-trips through.
        auto text = std::string(Z3_get_numeral_decimal_string(context, value, std::numeric_limits<double>::max_digits10));
        if (!text.empty() && text.back() == '?')
            text.pop_back();
        return static_cast<ygg::float_t>(std::stod(text));
    }

    /// A check since `begin` counted.
    static void count(std::chrono::steady_clock::time_point begin, Z3SolverStatistics& statistics)
    {
        ++statistics.checks;
        statistics.time += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin);
    }

    [[nodiscard]] ScheduleModel model_of(const z3::model& model, const Terms& terms, bool optimal) const
    {
        auto result = ScheduleModel {};
        for (const auto& timepoint : terms.timepoints)
            result.times.push_back(value_of(model, timepoint));
        for (const auto& duration : terms.durations)
            result.durations.push_back(value_of(model, duration));
        result.optimal = optimal;
        return result;
    }

    bool satisfiable(const ScheduleProgram& program, const Z3SolverOptions& options, Z3SolverStatistics& statistics)
    {
        const auto begin = std::chrono::steady_clock::now();
        auto& sink = fresh_solver(options);
        static_cast<void>(translate(program, sink, true));
        const auto result = sink.check();
        return answer(result, begin, result == z3::unknown ? sink.reason_unknown() : std::string(), options, statistics);
    }

    std::optional<ScheduleModel> schedule(const ScheduleProgram& program, const Z3SolverOptions& options, Z3SolverStatistics& statistics)
    {
        const auto begin = std::chrono::steady_clock::now();
        auto& sink = fresh_solver(options);
        const auto& translated = translate(program, sink, true);
        const auto result = sink.check();
        if (!answer(result, begin, result == z3::unknown ? sink.reason_unknown() : std::string(), options, statistics))
            return std::nullopt;
        return model_of(sink.get_model(), translated, true);
    }

    std::optional<ScheduleModel>
    optimize(const ScheduleProgram& program, SymbolicNodePosition objective, bool minimize, const Z3SolverOptions& options, Z3SolverStatistics& statistics)
    {
        const auto not_optimal = [&]
        {
            auto model = schedule(program, options, statistics);
            if (model.has_value())
                model->optimal = false;
            return model;
        };
        if (!program.linear(objective))
            return not_optimal();
        // Exactly, without the tolerance (which an optimum would use up): where only the tolerance admits a schedule, one
        // meeting the plan as tyr decides it, not proven optimal.
        const auto begin = std::chrono::steady_clock::now();
        auto optimizer = z3::optimize(context);
        optimizer.set(parameters(options));
        const auto& translated = translate(program, optimizer, false);
        const auto goal = minimize ? optimizer.minimize(translated.nodes.at(objective.value)) : optimizer.maximize(translated.nodes.at(objective.value));
        const auto result = optimizer.check();
        if (result == z3::unsat)
        {
            count(begin, statistics);
            return not_optimal();
        }
        static_cast<void>(answer(result,
                                 begin,
                                 result == z3::unknown ? std::string(Z3_optimize_get_reason_unknown(context, optimizer)) : std::string(),
                                 options,
                                 statistics));
        // Its optimum is attained where its bound is a number (not unbounded, no infinitesimal: a strict bound's infimum).
        const auto optimum = minimize ? optimizer.lower(goal) : optimizer.upper(goal);
        return model_of(optimizer.get_model(), translated, optimum.is_numeral());
    }
};

Z3Solver::Z3Solver(Z3SolverOptions options) : m_impl(), m_options(options), m_statistics() {}

// The context is made on the first check: a generator of a task whose values are all numbers never makes one.
Z3Solver::Impl& Z3Solver::impl()
{
    if (!m_impl)
        m_impl = std::make_unique<Impl>();
    return *m_impl;
}

Z3Solver::~Z3Solver() = default;

Z3Solver::Z3Solver(Z3Solver&&) noexcept = default;

Z3Solver& Z3Solver::operator=(Z3Solver&&) noexcept = default;

bool Z3Solver::satisfiable(const ScheduleProgram& program) { return impl().satisfiable(program, m_options, m_statistics); }

std::optional<ScheduleModel> Z3Solver::schedule(const ScheduleProgram& program) { return impl().schedule(program, m_options, m_statistics); }

std::optional<ScheduleModel> Z3Solver::optimize(const ScheduleProgram& program, SymbolicNodePosition objective, bool minimize)
{ return impl().optimize(program, objective, minimize, m_options, m_statistics); }

}
