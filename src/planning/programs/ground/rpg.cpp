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
void filter_rule_to_action(const RPGProgram<GroundTag>::RuleToActionMapping& source_mapping,
                           RPGProgram<GroundTag>::RuleToActionMapping& result_mapping,
                           const formalism::Repository& source_repository,
                           const datalog::FactSets& fact_sets)
{
    for (const auto& [source_index, actions] : source_mapping)
        if (datalog::is_statically_applicable(urd::resolve(source_index, source_repository), fact_sets))
            result_mapping[source_index].insert(result_mapping[source_index].end(), actions.begin(), actions.end());
}

datalog::Program<GroundTag> create_rpg_datalog_program(const formalism::PlanningTask<GroundTag>& planning_task,
                                                       CostMode cost_mode,
                                                       RPGProgram<GroundTag>::RuleToActionMapping& rule_to_action,
                                                       RPGProgram<GroundTag>::RuleToActionMapping& rule_to_end,
                                                       RPGProgram<GroundTag>::RunPredicatesMapping& run_predicates)
{
    const auto task = planning_task.task();
    auto source_repository = ygg::formalism::layer_over(planning_task.repository());
    auto source_rule_to_action = RPGProgram<GroundTag>::RuleToActionMapping {};
    auto source_rule_to_end = RPGProgram<GroundTag>::RuleToActionMapping {};
    const auto source_program = rpg_rules::create_rpg_program(task, source_rule_to_action, source_rule_to_end, run_predicates, cost_mode, *source_repository);
    const auto source_static_fact_sets = datalog::TaggedFactSets<formalism::StaticTag>(source_program.predicates<formalism::StaticTag>(),
                                                                                       source_program.functions<formalism::StaticTag>(),
                                                                                       source_program.atoms<formalism::StaticTag>(),
                                                                                       source_program.fterm_values<formalism::StaticTag>(),
                                                                                       source_program.context());
    auto source_mutable_fact_sets = datalog::MutableFactSets(source_program, source_program.context());
    datalog::insert_program_facts(source_mutable_fact_sets, source_program);
    const auto source_fact_sets = datalog::FactSets { source_static_fact_sets, source_mutable_fact_sets };

    auto repository = ygg::formalism::layer_over(source_repository);
    const auto program = datalog::remove_statically_inapplicable_rules(source_program, *repository);
    filter_rule_to_action(source_rule_to_action, rule_to_action, *source_repository, source_fact_sets);
    filter_rule_to_action(source_rule_to_end, rule_to_end, *source_repository, source_fact_sets);
    return datalog::Program<GroundTag>(program, std::move(repository));
}

}  // namespace

template<>
RPGProgram<GroundTag>::RPGProgram(const formalism::PlanningTask<GroundTag>& task, CostMode cost_mode, bool) :
    m_rule_to_action(),
    m_rule_to_end(),
    m_run_predicates(),
    m_datalog_program(create_rpg_datalog_program(task, cost_mode, m_rule_to_action, m_rule_to_end, m_run_predicates))
{
}

}  // namespace tyr::planning
