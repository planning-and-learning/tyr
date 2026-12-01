// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/formatter.hpp"

#include "tyr/planning/environments/deterministic/algorithms/iw/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/siw/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/symbolic_expression.hpp"
#include "tyr/planning/states/state_view.hpp"
#include "tyr/planning/successors/transition_label.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <array>
#include <string_view>
#include <cstddef>
#include <fmt/format.h>
#include <fmt/ostream.h>
#include <fmt/ranges.h>
#include <ranges>
#include <sstream>
#include <string>
#include <urd/format.hpp>
#include <yggdrasil/core/chrono.hpp>
#include <yggdrasil/io/iostream.hpp>

namespace
{
/// A plan's view written: its transitions, one per line: an action applied as its action binding, a durative action
/// started or ended as its kind and its binding, the next timed initial literals as their kind.
template<typename Plan>
fmt::format_context::iterator write_plan(const Plan& value, fmt::format_context& ctx)
{
    auto out = ctx.out();
    for (const auto& labeled_node : value.labeled_succ_nodes())
        urd::visit_view(labeled_node.label(),
                        [&](const auto& label)
                        {
                            const auto kind = label.kind();
                            const auto binding = label.binding();
                            if (!binding.has_value())
                                out = fmt::format_to(out, "{}\n", tyr::planning::to_string(kind));
                            else
                                urd::visit_view(*binding,
                                                [&](const auto& row)
                                                {
                                                    if (kind == tyr::planning::TransitionKind::APPLY)
                                                        out = fmt::format_to(out, "{}\n", std::make_pair(row, tyr::formalism::PlanFormatting()));
                                                    else
                                                        out = fmt::format_to(out,
                                                                             "{} {}\n",
                                                                             tyr::planning::to_string(kind),
                                                                             std::make_pair(row, tyr::formalism::PlanFormatting()));
                                                });
                        });
    return out;
}

/// A state's view written: its atoms, facts and numeric values.
template<typename State>
fmt::format_context::iterator write_state(const State& value, fmt::format_context& ctx)
{
    auto os = std::stringstream {};
    os << "State(\n";
    {
        ygg::IndentScope scope(os);
        os << ygg::print_indent;
        fmt::print(os, "static atoms = [{}]\n", fmt::join(value.template atoms<::tyr::formalism::StaticTag>(), ", "));
        os << ygg::print_indent;
        fmt::print(os, "fluent atoms = [{}]\n", fmt::join(value.fluent_facts() | std::views::filter([](const auto& fact) { return fact.has_value(); }), ", "));
        os << ygg::print_indent;
        fmt::print(os, "derived atoms = [{}]\n", fmt::join(value.template atoms<::tyr::formalism::DerivedTag>(), ", "));
        os << ygg::print_indent;
        fmt::print(os, "static numeric variables = [{}]\n", fmt::join(value.template fterm_values<::tyr::formalism::StaticTag>(), ", "));
        os << ygg::print_indent;
        fmt::print(os, "fluent numeric variables = [{}]\n", fmt::join(value.template fterm_values<::tyr::formalism::FluentTag>(), ", "));
    }

    os << ygg::print_indent << ")";
    return fmt::format_to(ctx.out(), "{}", os.view());
}
}

fmt::format_context::iterator fmt::formatter<tyr::planning::Task<::tyr::LiftedTag>>::format(const tyr::planning::Task<::tyr::LiftedTag>& value,
                                                                                            fmt::format_context& ctx) const
{ return fmt::format_to(ctx.out(), "{}", value.task()); }

fmt::format_context::iterator fmt::formatter<tyr::planning::Task<::tyr::GroundTag>>::format(const tyr::planning::Task<::tyr::GroundTag>& value,
                                                                                            fmt::format_context& ctx) const
{ return fmt::format_to(ctx.out(), "{}", value.task()); }

namespace
{
/// An expression's text as PDDL writes it: an operation (its operators) as (op left right).
struct ExpressionText
{
    std::string text;

    friend ExpressionText operator+(const ExpressionText& left, const ExpressionText& right) { return written("+", left, right); }

    friend ExpressionText operator-(const ExpressionText& left, const ExpressionText& right) { return written("-", left, right); }

    friend ExpressionText operator*(const ExpressionText& left, const ExpressionText& right) { return written("*", left, right); }

    friend ExpressionText operator/(const ExpressionText& left, const ExpressionText& right) { return written("/", left, right); }

private:
    static ExpressionText written(std::string_view symbol, const ExpressionText& left, const ExpressionText& right)
    { return ExpressionText { fmt::format("({} {} {})", symbol, left.text, right.text) }; }
};

/// The text of an expression's leaves (fold of its nodes): a number as itself, ?d<k> the duration at position k.
struct ExpressionTextAlgebra : tyr::formalism::OperatorAlgebra
{
    using Value = ExpressionText;

    Value number(ygg::float_t value) const { return Value { fmt::format("{}", value) }; }

    Value duration(tyr::planning::DurationPosition position) const { return Value { fmt::format("?d{}", position.value) }; }
};
}

fmt::format_context::iterator fmt::formatter<tyr::planning::SymbolicExpression>::format(const tyr::planning::SymbolicExpression& value,
                                                                                        fmt::format_context& ctx) const
{ return fmt::format_to(ctx.out(), "{}", tyr::planning::fold(value.nodes, value.root, ExpressionTextAlgebra {}).text); }

fmt::format_context::iterator fmt::formatter<tyr::planning::Statistics>::format(const tyr::planning::Statistics& value, fmt::format_context& ctx) const
{
    return fmt::format_to(ctx.out(),
                          "[Search] Search time: {} ms ({} ns)\n"
                          "[Search] Idle worker time: {} ms ({} ns)\n"
                          "[Search] Number of expanded states: {}\n"
                          "[Search] Number of generated successors: {}\n"
                          "[Search] Number of generated candidates: {}\n"
                          "[Search] Number of transferred candidates: {}\n"
                          "[Search] Communication overhead: {}\n"
                          "[Search] Number of dead-end states: {}\n"
                          "[Search] Number of pruned states: {}\n"
                          "[Search] Number of registered states: {}\n"
                          "[Search] State storage memory usage: {} bytes\n"
                          "[Search] Action bindings memory usage: {} bytes\n"
                          "[Search] Predicate bindings memory usage: {} bytes\n"
                          "[Search] Axiom bindings memory usage: {} bytes\n"
                          "[Search] Function bindings memory usage: {} bytes\n"
                          "[Search] Destination lock acquisitions: {}\n"
                          "[Search] Destination lock wait time: {} ms ({} ns)\n"
                          "[Search] Destination lock hold time: {} ms ({} ns)",
                          ygg::to_ms(value.search_time()),
                          ygg::to_ns(value.search_time()),
                          ygg::to_ms(value.idle_time()),
                          ygg::to_ns(value.idle_time()),
                          value.num_expanded(),
                          value.num_generated_successors(),
                          value.num_generated_candidates(),
                          value.num_transferred_candidates(),
                          value.communication_overhead(),
                          value.num_deadends(),
                          value.num_pruned(),
                          value.num_registered_states(),
                          value.state_storage_memory_usage(),
                          value.action_bindings_memory_usage(),
                          value.predicate_bindings_memory_usage(),
                          value.axiom_bindings_memory_usage(),
                          value.function_bindings_memory_usage(),
                          value.num_destination_lock_acquisitions(),
                          ygg::to_ms(value.destination_lock_wait_time()),
                          ygg::to_ns(value.destination_lock_wait_time()),
                          ygg::to_ms(value.destination_lock_hold_time()),
                          ygg::to_ns(value.destination_lock_hold_time()));
}

fmt::format_context::iterator fmt::formatter<tyr::planning::ProgressStatistics>::format(const tyr::planning::ProgressStatistics& value,
                                                                                        fmt::format_context& ctx) const
{
    if (value.empty())
    {
        return fmt::format_to(ctx.out(), "[Search] No progress statistics available.");
    }

    const auto& last = value.snapshots().back();
    return fmt::format_to(ctx.out(),
                          "[Search] Number of expanded states at last snapshot: {}\n"
                          "[Search] Number of generated successors at last snapshot: {}\n"
                          "[Search] Number of generated candidates at last snapshot: {}\n"
                          "[Search] Number of transferred candidates at last snapshot: {}\n"
                          "[Search] Number of deadend states at last snapshot: {}\n"
                          "[Search] Number of pruned states at last snapshot: {}",
                          last.num_expanded(),
                          last.num_generated_successors(),
                          last.num_generated_candidates(),
                          last.num_transferred_candidates(),
                          last.num_deadends(),
                          last.num_pruned());
}

template<::tyr::TaskKind Kind>
fmt::format_context::iterator fmt::formatter<tyr::planning::iw::Statistics<Kind>>::format(const tyr::planning::iw::Statistics<Kind>& value,
                                                                                          fmt::format_context& ctx) const
{
    if (const auto solution_arity = value.solution_arity())
        return fmt::format_to(ctx.out(), "[IW] Solution arity: {}", *solution_arity);
    return fmt::format_to(ctx.out(), "[IW] Solution arity: none");
}

template<::tyr::TaskKind Kind>
fmt::format_context::iterator fmt::formatter<tyr::planning::siw::Statistics<Kind>>::format(const tyr::planning::siw::Statistics<Kind>& value,
                                                                                           fmt::format_context& ctx) const
{
    const auto maximum_effective_width = value.maximum_effective_width();
    const auto average_effective_width = value.average_effective_width();
    return fmt::format_to(ctx.out(),
                          "[SIW] Maximum effective width: {}\n"
                          "[SIW] Average effective width: {}\n"
                          "[SIW] Number of solved subsearches: {}",
                          maximum_effective_width ? fmt::format("{}", *maximum_effective_width) : "none",
                          average_effective_width ? fmt::format("{}", *average_effective_width) : "none",
                          value.num_solved_subsearches());
}

template<::tyr::TaskKind Kind, typename R>
fmt::format_context::iterator
fmt::formatter<urd::borrowed_view<tyr::planning::Plan<tyr::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, R>>::format(
    const urd::borrowed_view<tyr::planning::Plan<tyr::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, R>& value,
    fmt::format_context& ctx) const
{ return write_plan(value, ctx); }

template<::tyr::TaskKind Kind, typename K>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tyr::planning::Plan<tyr::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, K>>::format(
    const urd::index_view<tyr::planning::Plan<tyr::DeterministicTag, Kind>, tyr::planning::StateRepository<Kind>, K>& value,
    fmt::format_context& ctx) const
{ return write_plan(value, ctx); }

template<::tyr::TaskKind Kind>
fmt::format_context::iterator fmt::formatter<::tyr::planning::SharedStateBuilderView<Kind>>::format(const ::tyr::planning::StateBuilderView<Kind>& value,
                                                                                                    fmt::format_context& ctx) const
{ return write_state(value, ctx); }

template<::tyr::TaskKind Kind>
fmt::format_context::iterator fmt::formatter<::tyr::planning::StateBuilderView<Kind>>::format(const ::tyr::planning::StateBuilderView<Kind>& value,
                                                                                              fmt::format_context& ctx) const
{ return write_state(value, ctx); }

template<tyr::TaskKind Kind>
fmt::format_context::iterator fmt::formatter<tyr::planning::TransitionLabel<Kind>>::format(const tyr::planning::TransitionLabel<Kind>& value,
                                                                                           fmt::format_context& ctx) const
{
    // Its case only where a condition it decides holds.
    const auto branch = value.branch.empty() ? std::string() : fmt::format(" [case {}]", fmt::join(value.branch, " "));
    if (!value.binding.has_value())
        return fmt::format_to(ctx.out(), "{}{}", tyr::planning::to_string(value.kind), branch);
    return fmt::format_to(ctx.out(), "{} {}{}", tyr::planning::to_string(value.kind), *value.binding, branch);
}

template struct fmt::formatter<tyr::planning::TransitionLabel<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::TransitionLabel<::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::iw::Statistics<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::siw::Statistics<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::PlanBuilderView<tyr::DeterministicTag, ::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::PlanRecordView<tyr::DeterministicTag, ::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::PlanView<tyr::DeterministicTag, ::tyr::GroundTag>>;
template struct fmt::formatter<::tyr::planning::SharedStateBuilderView<::tyr::GroundTag>>;
template struct fmt::formatter<::tyr::planning::StateBuilderView<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::iw::Statistics<::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::siw::Statistics<::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::PlanBuilderView<tyr::DeterministicTag, ::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::PlanRecordView<tyr::DeterministicTag, ::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::PlanView<tyr::DeterministicTag, ::tyr::LiftedTag>>;
template struct fmt::formatter<::tyr::planning::SharedStateBuilderView<::tyr::LiftedTag>>;
template struct fmt::formatter<::tyr::planning::StateBuilderView<::tyr::LiftedTag>>;
