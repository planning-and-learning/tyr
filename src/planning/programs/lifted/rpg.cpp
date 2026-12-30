// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/rpg.hpp"

#include "../common.hpp"
#include "../layered_program.hpp"
#include "../rpg_rules.hpp"
#include "tyr/datalog/translator/decompose_static_literals.hpp"
#include "tyr/datalog/translator/drop_achieved_heads.hpp"
#include "tyr/datalog/translator/renumber_variables.hpp"
#include "tyr/datalog/translator/restrict_variables.hpp"
#include "tyr/datalog/translator/split_rules.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <stdexcept>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::planning
{
namespace
{

/// Splits the rules of the program. The splitting maps each of its rules to those that replace it, except for the rules that derive nothing new.
std::pair<LayeredProgram, datalog::RuleSplitting> split_program(const LayeredProgram& source)
{
    // Splitting requires static literals over different variables, and keeps the restrictions of single variables in each rule.
    const auto [achieved, achieved_rules] = transform(source, datalog::drop_achieved_heads);
    const auto [decomposed, decomposed_rules] = transform(achieved, datalog::decompose_static_literals);
    const auto [restricted, restricted_rules] = transform(decomposed, datalog::restrict_variables);
    auto [result, splitting] = transform(restricted,
                                         [](formalism::ProgramView<LiftedTag> program, formalism::Repository& destination)
                                         {
                                             // Only rules of the program are inserted into its repository, as workspaces are indexed by rule.
                                             auto candidates = formalism::Repository(&program.context());
                                             return datalog::renumber_variables(program, datalog::split_rules(program, candidates), destination);
                                         });

    auto rules = decltype(splitting.rules) {};
    for (const auto& [rule, achieved_rule] : achieved_rules)
        rules.emplace(rule, splitting.rules.at(restricted_rules.at(decomposed_rules.at(achieved_rule))));
    splitting.rules = std::move(rules);
    return { std::move(result), std::move(splitting) };
}

/// Maps the rules that replace each rule to its actions.
RuleToActionMapping<LiftedTag> follow_rules(const RuleToActionMapping<LiftedTag>& rule_to_action, const datalog::RuleSplitting& splitting)
{
    auto result = RuleToActionMapping<LiftedTag> {};
    for (const auto& [rule, actions] : rule_to_action)
        if (const auto replacement = splitting.rules.find(rule); replacement != splitting.rules.end())
            for (const auto output : replacement->second)
                result[output].insert(result[output].end(), actions.begin(), actions.end());
    return result;
}

RPGProgram<LiftedTag>::Parts
create_parts(const formalism::PlanningTask<LiftedTag>& planning_task, CostMode cost_mode, bool split_rules, bool positive_normal_form)
{
    if (positive_normal_form)
        throw std::invalid_argument("Positive normal form needs a ground task: the complements of lifted atoms do not scale.");

    auto repository = ygg::formalism::layer_over(planning_task.repository());
    auto source = rpg_rules::create_rpg_program(planning_task.view(), cost_mode, *repository);
    auto program = LayeredProgram { source.program, std::move(repository) };
    if (!split_rules)
        return { .rule_to_action = std::move(source.actions.start),
                 .rule_to_end = std::move(source.actions.end),
                 .run_predicates = std::move(source.run_predicates),
                 .rule_splitting = {},
                 .complements = {},
                 .datalog_program = datalog::Program<LiftedTag>(program.program, std::move(program.repository)) };

    auto [result, splitting] = split_program(program);
    return { .rule_to_action = follow_rules(source.actions.start, splitting),
             .rule_to_end = follow_rules(source.actions.end, splitting),
             .run_predicates = std::move(source.run_predicates),
             .rule_splitting = std::move(splitting),
             .complements = {},
             .datalog_program = datalog::Program<LiftedTag>(result.program, std::move(result.repository)) };
}

}

template<>
RPGProgram<LiftedTag>::RPGProgram(TaskPtr<LiftedTag> task, CostMode cost_mode, bool split_rules, bool positive_normal_form) :
    m_task(std::move(task)),
    m_is_positive_normal_form(positive_normal_form),
    m_parts(create_parts(m_task->formalism_task(), cost_mode, split_rules, positive_normal_form))
{
}

}
