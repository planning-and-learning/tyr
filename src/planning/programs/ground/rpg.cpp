// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/rpg.hpp"

#include "../common.hpp"
#include "../rpg_rules.hpp"
#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/static_rule_filter.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/repository.hpp"

#include <utility>

namespace tyr::planning
{
namespace
{
/// The actions of the rules the static rule filter keeps: the filter's layer holds the source's rules as they are.
RPGProgram<GroundTag>::RuleToActionMapping filter_rule_to_action(const RPGProgram<GroundTag>::RuleToActionMapping& source_mapping,
                                                                 const formalism::Repository& source_repository,
                                                                 const datalog::FactSets& fact_sets)
{
    auto result = RPGProgram<GroundTag>::RuleToActionMapping {};
    for (const auto& [source_index, actions] : source_mapping)
        if (datalog::is_statically_applicable(urd::resolve(source_index, source_repository), fact_sets))
            result.emplace(source_index, actions);
    return result;
}

RPGProgram<GroundTag>::Parts create_parts(const formalism::PlanningTask<GroundTag>& planning_task, CostMode cost_mode)
{
    auto source_repository = ygg::formalism::layer_over(planning_task.repository());
    auto source = rpg_rules::create_rpg_program(planning_task.task(), cost_mode, *source_repository);
    const auto source_program = source.program;
    const auto source_static_fact_sets = datalog::TaggedFactSets<formalism::StaticTag>(source_program.predicates(formalism::StaticTag {}),
                                                                                       source_program.functions(formalism::StaticTag {}),
                                                                                       source_program.atoms(formalism::StaticTag {}),
                                                                                       source_program.fterm_values(formalism::StaticTag {}),
                                                                                       source_program.context());
    auto source_mutable_fact_sets = datalog::MutableFactSets(source_program, source_program.context());
    datalog::insert_program_facts(source_mutable_fact_sets, source_program);
    const auto source_fact_sets = datalog::FactSets { source_static_fact_sets, source_mutable_fact_sets };

    auto repository = ygg::formalism::layer_over(source_repository);
    const auto program = datalog::remove_statically_inapplicable_rules(source_program, *repository);
    return { .rule_to_action = filter_rule_to_action(source.rule_to_action, *source_repository, source_fact_sets),
             .rule_to_end = filter_rule_to_action(source.rule_to_end, *source_repository, source_fact_sets),
             .run_predicates = std::move(source.run_predicates),
             .rule_splitting = {},
             .datalog_program = datalog::Program<GroundTag>(program, std::move(repository)) };
}

}  // namespace

template<>
RPGProgram<GroundTag>::RPGProgram(const formalism::PlanningTask<GroundTag>& task, CostMode cost_mode, bool) : m_parts(create_parts(task, cost_mode))
{
}

}  // namespace tyr::planning
