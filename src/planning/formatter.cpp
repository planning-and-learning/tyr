// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/formatter.hpp"

#include "program_statistics.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/declarations_instantiations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/declarations_instantiations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/siw/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_builder.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_builder.hpp"
#include "tyr/planning/environments/general/successors/distribution_view.hpp"
#include "tyr/planning/environments/general/successors/successor_builder.hpp"
#include "tyr/planning/environments/general/successors/successor_view.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_view.hpp"
#include "tyr/planning/environments/successors/outcome_node_view.hpp"
#include "tyr/planning/environments/successors/successor_builder.hpp"
#include "tyr/planning/environments/successors/successor_view.hpp"
#include "tyr/planning/nodes/unextended_node_builder.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/storages/ground/state_layout.hpp"
#include "tyr/planning/states/storages/policies/config.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"
#include "tyr/planning/states/successor_hint.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/states/unextended_state_data.hpp"
#include "tyr/planning/states/unextended_state_view.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations_instantiations.hpp"
#include "tyr/planning/successors/ground/match_tree/match_tree.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/node_view.hpp"
#include "tyr/planning/successors/ground/match_tree/repository.hpp"
#include "tyr/planning/successors/schedule_recorder.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_builder.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <array>
#include <cstddef>
#include <fmt/format.h>
#include <fmt/ostream.h>
#include <fmt/ranges.h>
#include <ranges>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <urd/format.hpp>
#include <urd/out_of_line_instantiations.hpp>
#include <yggdrasil/core/chrono.hpp>
#include <yggdrasil/formatting/cista_formatters.hpp>
#include <yggdrasil/io/iostream.hpp>

namespace
{
/// A plan's view written: its transitions, one per line: an action applied as its action binding, a durative action
/// started or ended as its kind and its binding, the next timed initial literals as their kind.
template<typename Plan>
fmt::format_context::iterator write_plan(const Plan& value, fmt::format_context& ctx)
{
    auto out = ctx.out();
    for (const auto& successor : value.successors())
        tyr::planning::visit_transition(
            successor.label(),
            [&]<typename V>(const V& transition)
            {
                using T = urd::view_kind_t<V>;
                if constexpr (std::same_as<T, tyr::planning::ActionTransition>)
                    urd::visit_view(transition.binding(),
                                    [&](const auto& row)
                                    {
                                        if (tyr::formalism::is_durative(tyr::formalism::action_of(row)))
                                            out = fmt::format_to(out, "start {}\n", std::make_pair(row, tyr::formalism::PlanFormatting()));
                                        else
                                            out = fmt::format_to(out, "{}\n", std::make_pair(row, tyr::formalism::PlanFormatting()));
                                    });
                else if constexpr (std::same_as<T, tyr::planning::EndTransition>)
                    urd::visit_view(transition.binding(),
                                    [&](const auto& row) { out = fmt::format_to(out, "end {}\n", std::make_pair(row, tyr::formalism::PlanFormatting())); });
                else if constexpr (std::same_as<T, tyr::planning::TimedLiteralTransition>)
                    out = fmt::format_to(out, "timed literal\n");
                else
                    out = fmt::format_to(out, "initial\n");
            });
    return out;
}

/// A state's view written: its atoms (derived ones where it is extended), facts and numeric values.
template<typename State>
fmt::format_context::iterator write_state(const State& value, fmt::format_context& ctx)
{
    auto os = std::stringstream {};
    os << "State(\n";
    {
        ygg::IndentScope scope(os);
        os << ygg::print_indent;
        fmt::print(os, "static atoms = [{}]\n", fmt::join(value.atoms(::tyr::formalism::StaticTag {}), ", "));
        os << ygg::print_indent;
        fmt::print(os, "fluent atoms = [{}]\n", fmt::join(value.fluent_facts() | std::views::filter([](const auto& fact) { return fact.has_value(); }), ", "));
        if constexpr (requires { value.unextended(); })
        {
            os << ygg::print_indent;
            fmt::print(os, "derived atoms = [{}]\n", fmt::join(value.atoms(::tyr::formalism::DerivedTag {}), ", "));
        }
        os << ygg::print_indent;
        fmt::print(os, "static numeric variables = [{}]\n", fmt::join(value.fterm_values(::tyr::formalism::StaticTag {}), ", "));
        os << ygg::print_indent;
        fmt::print(os, "fluent numeric variables = [{}]\n", fmt::join(value.fterm_values(::tyr::formalism::FluentTag {}), ", "));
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

fmt::format_context::iterator fmt::formatter<tyr::planning::StateLayout<::tyr::GroundTag>>::format(const tyr::planning::StateLayout<::tyr::GroundTag>& value,
                                                                                                   fmt::format_context& ctx) const
{
    return fmt::format_to(ctx.out(),
                          "[Task] Number of fluent variables: {}\n"
                          "[Task] Static bits per state: {}\n"
                          "[Task] Fluent bits per state: {}\n"
                          "[Task] Numeric bits per state: {}",
                          value.fluent_infos.size(),
                          value.static_num_bits,
                          value.fluent_num_bits,
                          value.numeric_num_bits);
}

fmt::format_context::iterator fmt::formatter<tyr::planning::Statistics>::format(const tyr::planning::Statistics& value, fmt::format_context& ctx) const
{
    return fmt::format_to(ctx.out(),
                          "[Search] Search time: {} ms ({} ns)\n"
                          "[Search] Idle worker time: {} ms ({} ns)\n"
                          "[Search] Number of expanded states: {}\n"
                          "[Search] Number of queue pops: {}\n"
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
                          "[Search] Function bindings memory usage: {} bytes",
                          ygg::to_ms(value.search_time()),
                          ygg::to_ns(value.search_time()),
                          ygg::to_ms(value.idle_time()),
                          ygg::to_ns(value.idle_time()),
                          value.num_expanded(),
                          value.num_queue_pops(),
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
                          value.function_bindings_memory_usage());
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

fmt::format_context::iterator fmt::formatter<tyr::planning::WorkerStatistics>::format(const tyr::planning::WorkerStatistics& value,
                                                                                      fmt::format_context& ctx) const
{
    auto out = fmt::format_to(ctx.out(), "[Search] Worker utilization: {}", value.utilization);
    for (std::size_t i = 0; i < value.workers.size(); ++i)
    {
        const auto& worker = value.workers[i];
        out = fmt::format_to(out,
                             "\n[Search] Worker {}: idle={} ns, expanded={}, generated={}, deadends={}, pruned={}, registered={}, state_storage={} bytes"
                             "\n[Search] Worker {} communication: generated_candidates={}, transferred_candidates={}",
                             i,
                             ygg::to_ns(worker.idle_time()),
                             worker.num_expanded(),
                             worker.num_generated_successors(),
                             worker.num_deadends(),
                             worker.num_pruned(),
                             worker.num_registered_states(),
                             worker.state_storage_memory_usage(),
                             i,
                             worker.num_generated_candidates(),
                             worker.num_transferred_candidates());
    }
    return out;
}

namespace
{
std::string_view name_of(tyr::planning::SearchStatus status)
{
    using enum tyr::planning::SearchStatus;
    switch (status)
    {
        case IN_PROGRESS:
            return "IN_PROGRESS";
        case OUT_OF_TIME:
            return "OUT_OF_TIME";
        case OUT_OF_STATES:
            return "OUT_OF_STATES";
        case FAILED:
            return "FAILED";
        case EXHAUSTED:
            return "EXHAUSTED";
        case CYCLE:
            return "CYCLE";
        case SOLVED:
            return "SOLVED";
        case UNSOLVABLE:
            return "UNSOLVABLE";
    }
    throw std::logic_error("name_of(...): unknown search status.");
}
}

template<::tyr::TaskKind Kind>
fmt::format_context::iterator fmt::formatter<tyr::planning::SuccessorGenerator<Kind>>::format(const tyr::planning::SuccessorGenerator<Kind>& value,
                                                                                              fmt::format_context& ctx) const
{ return tyr::planning::format_summary(value.statistics(), "Successor generator", ctx); }

template<::tyr::TaskKind Kind>
fmt::format_context::iterator fmt::formatter<tyr::planning::AxiomEvaluator<Kind>>::format(const tyr::planning::AxiomEvaluator<Kind>& value,
                                                                                          fmt::format_context& ctx) const
{ return tyr::planning::format_summary(value.statistics(), "Axiom evaluator", ctx); }

template<::tyr::TaskKind Kind>
fmt::format_context::iterator fmt::formatter<tyr::planning::StateRepository<Kind>>::format(const tyr::planning::StateRepository<Kind>& value,
                                                                                           fmt::format_context& ctx) const
{
    using State = tyr::planning::UnextendedState<Kind>;
    return fmt::format_to(ctx.out(), "[StateRepository] {}: count={}, memory={} bytes", State::name, value.template size<State>(), value.memory_usage());
}

template<::tyr::TaskKind Kind>
fmt::format_context::iterator fmt::formatter<tyr::planning::SearchResult<Kind>>::format(const tyr::planning::SearchResult<Kind>& value,
                                                                                        fmt::format_context& ctx) const
{
    if (!value.plan)
        return fmt::format_to(ctx.out(), "SearchResult(status={})", name_of(value.status));
    return fmt::format_to(ctx.out(), "SearchResult(status={}, plan_length={}, plan_cost={})", name_of(value.status), value.plan->size(), value.plan->cost());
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

template<::tyr::TaskKind Kind>
fmt::format_context::iterator
fmt::formatter<::tyr::planning::SharedUnextendedStateBuilderView<Kind>>::format(const ::tyr::planning::UnextendedStateBuilderView<Kind>& value,
                                                                                fmt::format_context& ctx) const
{ return write_state(value, ctx); }

template<::tyr::TaskKind Kind>
fmt::format_context::iterator
fmt::formatter<::tyr::planning::UnextendedStateBuilderView<Kind>>::format(const ::tyr::planning::UnextendedStateBuilderView<Kind>& value,
                                                                          fmt::format_context& ctx) const
{ return write_state(value, ctx); }

template<::tyr::TaskKind Kind>
fmt::format_context::iterator
fmt::formatter<::tyr::planning::ExtendedStateBuilderView<Kind>>::format(const ::tyr::planning::ExtendedStateBuilderView<Kind>& value,
                                                                        fmt::format_context& ctx) const
{ return write_state(value, ctx); }

template struct fmt::formatter<tyr::planning::SuccessorGenerator<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::AxiomEvaluator<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::StateRepository<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::SearchResult<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::iw::Statistics<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::siw::Statistics<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::PlanBuilderView<tyr::DeterministicTag, ::tyr::GroundTag>>;
template struct fmt::formatter<::tyr::planning::SharedUnextendedStateBuilderView<::tyr::GroundTag>>;
template struct fmt::formatter<::tyr::planning::UnextendedStateBuilderView<::tyr::GroundTag>>;
template struct fmt::formatter<::tyr::planning::ExtendedStateBuilderView<::tyr::GroundTag>>;
template struct fmt::formatter<tyr::planning::SuccessorGenerator<::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::AxiomEvaluator<::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::StateRepository<::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::SearchResult<::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::iw::Statistics<::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::siw::Statistics<::tyr::LiftedTag>>;
template struct fmt::formatter<tyr::planning::PlanBuilderView<tyr::DeterministicTag, ::tyr::LiftedTag>>;
template struct fmt::formatter<::tyr::planning::SharedUnextendedStateBuilderView<::tyr::LiftedTag>>;
template struct fmt::formatter<::tyr::planning::UnextendedStateBuilderView<::tyr::LiftedTag>>;
template struct fmt::formatter<::tyr::planning::ExtendedStateBuilderView<::tyr::LiftedTag>>;

// The writers of tyr::planning::match_tree::Repository<tyr::formalism::ActionVariant<tyr::GroundTag>>'s builders and their views, and the comparisons and
// hashes of the builders (urd::out_of_line: tyr/planning/successors/ground/match_tree/declarations.hpp).
URD_OUT_OF_LINE(tyr::planning::match_tree::Repository<tyr::formalism::ActionVariant<tyr::GroundTag>>, 5)

// The writers of tyr::planning::match_tree::Repository<tyr::formalism::Axiom<tyr::GroundTag>>'s builders and their views, and the comparisons and hashes of the
// builders (urd::out_of_line: tyr/planning/successors/ground/match_tree/declarations.hpp).
URD_OUT_OF_LINE(tyr::planning::match_tree::Repository<tyr::formalism::Axiom<tyr::GroundTag>>, 5)

// The writers of tyr::planning::StateRepository<tyr::GroundTag>'s builders and their views, and the comparisons and hashes of the builders
// (urd::out_of_line: tyr/planning/declarations.hpp).
URD_OUT_OF_LINE(tyr::planning::StateRepository<tyr::GroundTag>, 22)

// The writers of tyr::planning::StateRepository<tyr::LiftedTag>'s builders and their views, and the comparisons and hashes of the builders
// (urd::out_of_line: tyr/planning/declarations.hpp).
URD_OUT_OF_LINE(tyr::planning::StateRepository<tyr::LiftedTag>, 22)
