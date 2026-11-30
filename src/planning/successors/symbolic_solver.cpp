// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/symbolic_solver.hpp"

#include "tyr/formalism/arithmetic_operator_utils.hpp"
#include "tyr/formalism/boolean_operator_utils.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/numeric_effect_operator_utils.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_builder.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <z3++.h>

namespace tyr::planning
{

namespace
{
/// The base of the decimal digits a number is written in for Z3 (its exact rational).
constexpr auto decimal_base = 10;
}

struct SymbolicSolver::Impl
{
    z3::context context;
    z3::solver solver;
    std::chrono::milliseconds timeout { default_solver_timeout };
    std::size_t checks = 0;
    std::chrono::nanoseconds time { 0 };

    Impl() : solver(context) {}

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
        throw std::logic_error("SymbolicSolver: unknown arithmetic operation.");
    }

    /// A number as Z3's exact rational (a double is m * 2^e).
    z3::expr number(ygg::float_t value)
    {
        if (!std::isfinite(value))
            throw std::invalid_argument("SymbolicSolver: a constraint with a number that is not finite.");
        auto exponent = 0;
        const auto fraction = std::frexp(static_cast<double>(value), &exponent);
        // The significand as an integer: the fraction scaled by its bits.
        constexpr auto significand_bits = std::numeric_limits<double>::digits;
        const auto mantissa = static_cast<std::int64_t>(std::ldexp(fraction, significand_bits));
        exponent -= significand_bits;
        auto power = std::string("1");
        for (auto i = 0; i < std::abs(exponent); ++i)
        {
            // power *= 2, in decimal.
            auto carry = 0;
            for (auto digit = power.rbegin(); digit != power.rend(); ++digit)
            {
                const auto doubled = ((*digit - '0') * 2) + carry;
                *digit = static_cast<char>('0' + (doubled % decimal_base));
                carry = doubled / decimal_base;
            }
            if (carry != 0)
                power.insert(power.begin(), static_cast<char>('0' + carry));
        }
        const auto numerator = std::to_string(mantissa);
        if (exponent >= 0)
            return context.real_val(numerator.c_str()) * context.real_val(power.c_str());
        return context.real_val(fmt::format("{}/{}", numerator, power).c_str());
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
        throw std::logic_error("SymbolicSolver: unknown comparator.");
    }

    /// A bound of the network, as the network decides it (TemporalNetwork: its tolerance at the bound's value; none where
    /// `tolerant` is false).
    z3::expr bound(const z3::expr& difference, TemporalBound value, bool tolerant)
    {
        const auto slack = tolerant ? number(ygg::FloatTolerance<ygg::float_t>::tolerance(value.value, 0)) : context.real_val(0);
        return value.strict ? difference < number(value.value) - slack : difference <= number(value.value) + slack;
    }

    /// The variables of a check: each timepoint's time, each duration variable's value (an ended one's: its end's time
    /// minus its start's), and each node's expression.
    struct Variables
    {
        std::vector<z3::expr> timepoints;
        std::vector<z3::expr> durations;
        std::vector<z3::expr> nodes;
    };

    /// Adds what `parts` requires (satisfiable) to `sink` (a solver, or an optimize), as tyr decides it where `tolerant`.
    template<typename Sink>
    Variables assert_parts(const TimelineBuilder& parts, Sink& sink, bool tolerant)
    {
        auto variables = Variables {};
        const auto& network = parts.network;
        for (std::size_t i = 0; i < network.size(); ++i)
            variables.timepoints.push_back(context.real_const(fmt::format("t{}", i).c_str()));
        sink.add(variables.timepoints.front() == context.real_val(0));
        for (std::uint32_t i = 0; i < network.size(); ++i)
            for (std::uint32_t j = 0; j < network.size(); ++j)
            {
                const auto value = network.distance(Timepoint(i), Timepoint(j));
                if (i == j || value.value == temporal_infinity)
                    continue;
                sink.add(bound(variables.timepoints[j] - variables.timepoints[i], value, tolerant));
            }

        for (std::size_t k = 0; k < parts.durations.size(); ++k)
        {
            const auto& duration = parts.durations[k];
            if (duration.end != open_end)
            {
                variables.durations.push_back(variables.timepoints[duration.end.value] - variables.timepoints[duration.start.value]);
                continue;
            }
            auto variable = context.real_const(fmt::format("d{}", k).c_str());
            sink.add(variable >= context.real_val(0));
            for (const auto& open : parts.open)
                if (open.duration.value == k)
                {
                    sink.add(bound(-variable, TemporalBound { -open.min_duration.value, open.min_duration.strict }, tolerant));
                    if (open.max_duration.value != temporal_infinity)
                        sink.add(bound(variable, open.max_duration, tolerant));
                }
            variables.durations.push_back(variable);
        }

        auto& nodes = variables.nodes;
        // The pool bottom-up (each node after its operands): each node's expression once.
        for (const auto& node : parts.nodes)
            nodes.push_back(std::visit(
                [&]<typename Node>(const Node& part) -> z3::expr
                {
                    if constexpr (std::same_as<Node, SymbolicNumber>)
                        return number(part.value);
                    else if constexpr (std::same_as<Node, SymbolicDuration>)
                        return variables.durations[part.position.value];
                    else
                        return operation(sink, part.operation, nodes[part.left.value], nodes[part.right.value]);
                },
                node));
        for (const auto& constraint : parts.constraints)
            sink.add(compare(constraint.comparator, nodes[constraint.left.value], nodes[constraint.right.value], tolerant));
        return variables;
    }

    /// The solver, reset, its timeout set.
    z3::solver& fresh_solver()
    {
        solver.reset();
        auto parameters = z3::params(context);
        parameters.set("timeout", static_cast<unsigned>(timeout.count()));
        solver.set(parameters);
        return solver;
    }

    /// The answer of `result`: whether some schedule meets what is asserted; SolverUnknown without one (`reason`).
    bool answer(z3::check_result result, std::chrono::steady_clock::time_point begin, const std::string& reason)
    {
        ++checks;
        time += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin);
        if (result == z3::sat)
            return true;
        if (result == z3::unsat)
            return false;
        throw SolverUnknown(fmt::format("SymbolicSolver: no answer whether a schedule meets the constraints over durations ({}; timeout {} ms: "
                                        "SymbolicSolver::set_timeout).",
                                        reason,
                                        timeout.count()));
    }

    /// A model's value of `expression` as a number (a rational, or an algebraic number: a root of a nonlinear
    /// constraint, by its decimal expansion).
    [[nodiscard]] ygg::float_t value_of(const z3::model& model, const z3::expr& expression) const
    {
        const auto value = model.eval(expression, true);
        // As many decimal digits as a double round-trips through.
        auto text = std::string(Z3_get_numeral_decimal_string(context, value, std::numeric_limits<double>::max_digits10));
        if (!text.empty() && text.back() == '?')
            text.pop_back();
        return static_cast<ygg::float_t>(std::stod(text));
    }

    [[nodiscard]] SymbolicSolver::Model model_of(const z3::model& model, const Variables& variables, bool optimal) const
    {
        auto result = SymbolicSolver::Model {};
        for (const auto& timepoint : variables.timepoints)
            result.times.push_back(value_of(model, timepoint));
        for (const auto& duration : variables.durations)
            result.durations.push_back(value_of(model, duration));
        result.optimal = optimal;
        return result;
    }

    bool satisfiable(const TimelineBuilder& parts)
    {
        const auto begin = std::chrono::steady_clock::now();
        auto& sink = fresh_solver();
        static_cast<void>(assert_parts(parts, sink, true));
        const auto result = sink.check();
        return answer(result, begin, result == z3::unknown ? sink.reason_unknown() : std::string());
    }

    std::optional<SymbolicSolver::Model> schedule(const TimelineBuilder& parts)
    {
        const auto begin = std::chrono::steady_clock::now();
        auto& sink = fresh_solver();
        const auto variables = assert_parts(parts, sink, true);
        const auto result = sink.check();
        if (!answer(result, begin, result == z3::unknown ? sink.reason_unknown() : std::string()))
            return std::nullopt;
        return model_of(sink.get_model(), variables, true);
    }

    /// Whether every constraint of `parts` and its node `objective` are linear in the durations: no product of two
    /// expressions that read durations, no division by one.
    static bool linear(const TimelineBuilder& parts, SymbolicNodePosition objective)
    {
        // The pool bottom-up: whether each node reads a duration, and whether it is linear in them.
        auto reads = std::vector<bool>();
        auto linear_nodes = std::vector<bool>();
        for (const auto& node : parts.nodes)
        {
            const auto* operation = std::get_if<SymbolicOperation>(&node);
            if (operation == nullptr)
            {
                reads.push_back(std::holds_alternative<SymbolicDuration>(node));
                linear_nodes.push_back(true);
                continue;
            }
            const auto left = operation->left;
            const auto right = operation->right;
            const auto product_of_durations = operation->operation == formalism::ArithmeticOperatorKind::Mul && reads[left.value] && reads[right.value];
            const auto division_by_duration = operation->operation == formalism::ArithmeticOperatorKind::Div && reads[right.value];
            reads.push_back(reads[left.value] || reads[right.value]);
            linear_nodes.push_back(linear_nodes[left.value] && linear_nodes[right.value] && !product_of_durations && !division_by_duration);
        }
        return linear_nodes.at(objective.value)
               && std::ranges::all_of(parts.constraints,
                                      [&](const SymbolicConstraint& constraint) { return linear_nodes[constraint.left.value] && linear_nodes[constraint.right.value]; });
    }

    std::optional<SymbolicSolver::Model> optimize(const TimelineBuilder& parts, SymbolicNodePosition objective, bool minimize)
    {
        if (!linear(parts, objective))
        {
            auto model = schedule(parts);
            if (model.has_value())
                model->optimal = false;
            return model;
        }
        // Exactly, without the tolerance (which an optimum would use up): where only the tolerance admits a schedule, one
        // meeting the plan as tyr decides it, not proven optimal.
        const auto begin = std::chrono::steady_clock::now();
        auto optimizer = z3::optimize(context);
        auto parameters = z3::params(context);
        parameters.set("timeout", static_cast<unsigned>(timeout.count()));
        optimizer.set(parameters);
        const auto variables = assert_parts(parts, optimizer, false);
        const auto goal = minimize ? optimizer.minimize(variables.nodes.at(objective.value)) : optimizer.maximize(variables.nodes.at(objective.value));
        const auto result = optimizer.check();
        if (result == z3::unsat)
        {
            ++checks;
            time += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin);
            auto model = schedule(parts);
            if (model.has_value())
                model->optimal = false;
            return model;
        }
        static_cast<void>(answer(result, begin, result == z3::unknown ? std::string(Z3_optimize_get_reason_unknown(context, optimizer)) : std::string()));
        // Its optimum is attained where its bound is a number (not unbounded, no infinitesimal: a strict bound's infimum).
        const auto optimum = minimize ? optimizer.lower(goal) : optimizer.upper(goal);
        return model_of(optimizer.get_model(), variables, optimum.is_numeral());
    }
};

// The context is made on the first check: a generator of a task whose values are all numbers never makes one.
SymbolicSolver::SymbolicSolver() = default;

SymbolicSolver::Impl& SymbolicSolver::impl()
{
    if (!m_impl)
        m_impl = std::make_unique<Impl>();
    return *m_impl;
}

SymbolicSolver::~SymbolicSolver() = default;

SymbolicSolver::SymbolicSolver(SymbolicSolver&&) noexcept = default;

SymbolicSolver& SymbolicSolver::operator=(SymbolicSolver&&) noexcept = default;

std::chrono::milliseconds SymbolicSolver::timeout() const noexcept { return m_timeout; }

void SymbolicSolver::set_timeout(std::chrono::milliseconds timeout) noexcept { m_timeout = timeout; }

bool SymbolicSolver::satisfiable(const TimelineBuilder& parts)
{
    auto& solver = impl();
    solver.timeout = m_timeout;
    return solver.satisfiable(parts);
}

std::optional<SymbolicSolver::Model> SymbolicSolver::schedule(const TimelineBuilder& parts)
{
    auto& solver = impl();
    solver.timeout = m_timeout;
    return solver.schedule(parts);
}

std::optional<SymbolicSolver::Model> SymbolicSolver::optimize(const TimelineBuilder& parts, SymbolicNodePosition objective, bool minimize)
{
    auto& solver = impl();
    solver.timeout = m_timeout;
    return solver.optimize(parts, objective, minimize);
}

std::size_t SymbolicSolver::checks() const noexcept { return m_impl ? m_impl->checks : 0; }

std::chrono::nanoseconds SymbolicSolver::check_time() const noexcept { return m_impl ? m_impl->time : std::chrono::nanoseconds { 0 }; }

}
