// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/rpg.hpp"

#include "../common.hpp"
#include "../rpg_rules.hpp"
#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/static_rule_filter.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/tasks/ground/task.hpp"

#include <utility>

namespace tyr::planning
{
namespace
{
/// The rows of the actions of the rules the static rule filter keeps, in the task's repository: the filter's layer holds
/// the source's rules as they are.
RuleToActionBindingMapping<GroundTag> create_rule_to_binding(const RuleToActionMapping<GroundTag>& source_mapping,
                                                             const formalism::Repository& source_repository,
                                                             const formalism::Repository& task_repository,
                                                             const datalog::FactSets& fact_sets)
{
    auto result = RuleToActionBindingMapping<GroundTag> {};
    for (const auto& [source_index, actions] : source_mapping)
    {
        if (!datalog::is_statically_applicable(urd::resolve(source_index, source_repository), fact_sets))
            continue;
        auto rows = urd::Sequence<formalism::ActionRowView> {};
        rows.reserve(actions.size());
        for (const auto action : actions)
            rows.push_back(urd::resolve(formalism::row_of(action).index(), task_repository));
        result.insert_or_assign(source_index, std::move(rows));
    }
    return result;
}

/// Maps the rules that replace those of `mapping` to their actions, in `result`.
void follow_rules(const RuleToActionMapping<GroundTag>& mapping, const datalog::PositiveNormalForm::RuleMapping& rules, RuleToActionMapping<GroundTag>& result)
{
    for (const auto& [rule, actions] : mapping)
        if (const auto it = rules.find(rule); it != rules.end())
            result[it->second].insert(result[it->second].end(), actions.begin(), actions.end());
}

/// Puts the program of `source`, the delete-free program of `task`, into positive normal form, written into `repository`: its
/// rules are then the program's, and those that make complements hold.
RelaxedComplements
normalize(formalism::TaskView<GroundTag> task, CostMode cost_mode, rpg_rules::DeleteFreeProgram<GroundTag>& source, formalism::Repository& repository)
{
    auto deletes = rpg_rules::ActionRules<GroundTag> {};
    auto normal_form = datalog::to_positive_normal_form(
        source.program,
        [&](const auto& complements)
        {
            deletes = rpg_rules::create_delete_rules(task, cost_mode, source.run_predicates, complements, repository);
            return deletes.rules;
        },
        repository);
    source.program = normal_form.program;
    for (const auto mapping : { &rpg_rules::ActionRules<GroundTag>::start, &rpg_rules::ActionRules<GroundTag>::end })
    {
        auto rules = RuleToActionMapping<GroundTag> {};
        follow_rules(source.actions.*mapping, normal_form.rules, rules);
        follow_rules(deletes.*mapping, normal_form.deletes, rules);
        source.actions.*mapping = std::move(rules);
    }

    auto rows = decltype(RelaxedComplements::fluent_rows) {};
    for (const auto& [atom, complement] : normal_form.fluent_complements)
        rows.emplace_back(urd::resolve(atom, repository).row().index(), urd::resolve(complement, repository).row().index());
    return { std::move(normal_form.fluent_complements), std::move(normal_form.derived_complements), std::move(rows) };
}

RPGProgram<GroundTag>::Parts create_parts(const formalism::PlanningTask<GroundTag>& planning_task, CostMode cost_mode, bool positive_normal_form)
{
    auto source_repository = ygg::formalism::layer_over(planning_task.repository());
    auto source = rpg_rules::create_rpg_program(planning_task.view(), cost_mode, *source_repository, positive_normal_form);
    auto complements = RelaxedComplements {};
    if (positive_normal_form)
    {
        auto normal_repository = ygg::formalism::layer_over(source_repository);
        complements = normalize(planning_task.view(), cost_mode, source, *normal_repository);
        source_repository = std::move(normal_repository);
    }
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
    return { .rule_to_action = create_rule_to_binding(source.actions.start, *source_repository, *planning_task.repository(), source_fact_sets),
             .rule_to_end = create_rule_to_binding(source.actions.end, *source_repository, *planning_task.repository(), source_fact_sets),
             .run_predicates = std::move(source.run_predicates),
             .rule_splitting = {},
             .complements = std::move(complements),
             .datalog_program = datalog::Program<GroundTag>(program, std::move(repository)) };
}

}  // namespace

template<>
RPGProgram<GroundTag>::RPGProgram(TaskPtr<GroundTag> task, CostMode cost_mode, bool, bool positive_normal_form) :
    m_task(std::move(task)),
    m_is_positive_normal_form(positive_normal_form),
    m_parts(create_parts(m_task->formalism_task(), cost_mode, positive_normal_form))
{
}

}  // namespace tyr::planning
