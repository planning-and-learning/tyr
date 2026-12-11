// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/rpg.hpp"

#include "../common.hpp"
#include "../layered_program.hpp"
#include "../rpg_rules.hpp"
#include "tyr/datalog/rule_splitting.hpp"
#include "tyr/datalog/static_literal_decomposition.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/repository.hpp"

#include <utility>

namespace tyr::planning
{
namespace
{
auto create_rpg_datalog_program(const formalism::PlanningTask<LiftedTag>& planning_task,
                                CostMode cost_mode,
                                bool split_rules,
                                RPGProgram<LiftedTag>::RuleToActionMapping& rule_to_action,
                                RPGProgram<LiftedTag>::RuleToActionMapping& rule_to_end,
                                RPGProgram<LiftedTag>::RunPredicatesMapping& run_predicates,
                                datalog::RuleSplitting& rule_splitting)
{
    require_unit_cost(cost_mode);

    const auto task = planning_task.task();
    auto repository = layer_over(planning_task.repository());
    const auto program = rpg_rules::create_rpg_program(task, rule_to_action, rule_to_end, run_predicates, *repository);
    auto result = LayeredProgram { program, std::move(repository) };

    if (split_rules)
    {
        // Each transform maps the rules of its source to its output: the actions follow their rules.
        const auto map_rules = [&](const datalog::RuleMapping& rules)
        {
            for (auto* mapping : { &rule_to_action, &rule_to_end })
            {
                auto mapped = RPGProgram<LiftedTag>::RuleToActionMapping {};
                for (const auto& [rule, actions] : *mapping)
                {
                    auto& mapped_actions = mapped[rules.at(rule)];
                    mapped_actions.insert(mapped_actions.end(), actions.begin(), actions.end());
                }
                *mapping = std::move(mapped);
            }
        };
        auto rules = datalog::RuleMapping {};
        result = transform(result, rules, decompose_static_literals_pass());
        map_rules(rules);
        result = transform(result,
                           rules,
                           [&](formalism::ProgramView<LiftedTag> source, formalism::Repository& destination, datalog::RuleMapping& output_rules)
                           {
                               const auto output = datalog::split_rules(source, destination, rule_splitting);
                               output_rules = rule_splitting.rules;
                               return output;
                           });
        map_rules(rules);
    }

    return datalog::Program<LiftedTag>(result.program, std::move(result.repository));
}

}

template<>
RPGProgram<LiftedTag>::RPGProgram(const formalism::PlanningTask<LiftedTag>& task, CostMode cost_mode, bool split_rules) :
    m_rule_to_action(),
    m_rule_to_end(),
    m_run_predicates(),
    m_rule_splitting(),
    m_datalog_program(create_rpg_datalog_program(task, cost_mode, split_rules, m_rule_to_action, m_rule_to_end, m_run_predicates, m_rule_splitting))
{
    // std::cout << m_datalog_program.program() << std::endl;
}

}
