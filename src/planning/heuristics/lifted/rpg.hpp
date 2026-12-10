// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_LIFTED_HEURISTICS_RPG_HPP_
#define TYR_SRC_PLANNING_LIFTED_HEURISTICS_RPG_HPP_

#include "../rpg.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/rule_instance.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/formalism/datalog/grounder.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <cassert>
#include <fmt/ostream.h>
#include <iostream>
#include <optional>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::planning::detail
{

template<>
struct RPGPolicy<LiftedTag>
{
    using Action = formalism::ActionRowView;

    template<typename Workspace>
    static std::optional<formalism::AtomView<GroundTag, formalism::FluentTag>>
    translate_cut_atom(const RPGDefinition<LiftedTag>& definition, Workspace& workspace, formalism::PredicateRowView<formalism::FluentTag> head)
    {
        // Programs add no fluent predicates: the head's predicate is the task's.
        auto& repository = *definition.task->repository();
        auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::FluentTag>>(workspace.planning_builder);
        atom->row = urd::copy(head, repository, workspace.planning_builder);
        return repository.insert(*atom, workspace.planning_builder).first;
    }

    template<typename Workspace>
    static std::optional<formalism::RuleBodyView<GroundTag>>
    set_goal(RPGDefinition<LiftedTag>&, Workspace&, formalism::ConjunctiveConditionView<GroundTag>) noexcept
    {
        // Lifted ground bindings live in the evaluation repository, which reset_evaluation()
        // clears. The goal is therefore materialized in begin_state_evaluation() after the reset.
        return std::nullopt;
    }

    template<typename Workspace>
    static std::optional<formalism::RuleBodyView<GroundTag>>
    begin_state_evaluation(RPGDefinition<LiftedTag>& definition, Workspace& workspace, formalism::ConjunctiveConditionView<GroundTag> source_goal)
    {
        workspace.reset_evaluation();
        // Lifted ground bindings live in the evaluation repository and must be restored after it is cleared.
        return materialize_goal(definition, workspace, source_goal);
    }

    static bool is_action_witness(const RPGDefinition<LiftedTag>& definition, const datalog::WitnessAnnotation<LiftedTag>& witness)
    { return definition.rpg_program.rule_to_action_mapping().contains(witness.rule_key().template get<formalism::Rule<LiftedTag>>()); }

    /// Grounds every action `mapping` (one of the program's) maps the witness's rule to, with the binding the witness
    /// recovers.
    template<typename Workspace, typename Callback>
    static void for_each_action_binding(const RPGDefinition<LiftedTag>& definition,
                                        const RPGProgram<LiftedTag>::RuleToActionMapping& mapping,
                                        Workspace& workspace,
                                        const datalog::WitnessAnnotation<LiftedTag>& witness,
                                        Callback callback)
    {
        const auto it = mapping.find(witness.rule_key().template get<formalism::Rule<LiftedTag>>());
        if (it == mapping.end())
            return;

        auto grounder_context = formalism::GroundingContext { workspace.planning_builder, *definition.task->repository(), workspace.binding };
        workspace.binding.clear();
        auto recovered = false;
        const auto& origins = definition.rpg_program.rule_splitting().origins;
        if (const auto origin = origins.find(witness.rule_key().template get<formalism::Rule<LiftedTag>>()); origin != origins.end())
        {
            workspace.binding.resize(origin->second.num_source_variables);
            recover_split_binding(definition, workspace, witness);
            recovered = true;
        }
        if (!recovered)
        {
            const auto rule_binding = urd::resolve(witness.rule_key(), *workspace.workspace_repository);
            for (const auto object : rule_binding.template get<urd::index<formalism::Object>>())
                workspace.binding.push_back(object);
        }
        for (const auto action : it->second)
            callback(formalism::ground(action, grounder_context).first);
    }

    /// Writes the objects that the witness of a split rule binds to its variables' positions among the source rule's variables,
    /// and those of the projections it uses, through the witnesses of their atoms.
    template<typename Workspace>
    static void recover_split_binding(const RPGDefinition<LiftedTag>& definition, Workspace& workspace, const datalog::WitnessAnnotation<LiftedTag>& witness)
    {
        const auto& origin = definition.rpg_program.rule_splitting().origins.at(witness.rule_key().template get<formalism::Rule<LiftedTag>>());
        const auto rule_binding = urd::resolve(witness.rule_key(), *workspace.workspace_repository);
        auto position = static_cast<size_t>(0);
        for (const auto object : rule_binding.template get<urd::index<formalism::Object>>())
            workspace.binding[origin.source_positions[position++]] = object;

        const auto& projection_rules = definition.rpg_program.rule_splitting().projection_rules;
        visit_witness_rule_instance(workspace,
                                    witness,
                                    [&](const auto& instance)
                                    {
                                        for (const auto literal : instance.body().template literals<formalism::DerivedTag>())
                                        {
                                            if (!projection_rules.contains(literal.atom().predicate().index()))
                                                continue;
                                            const auto* annotation = workspace.annotations.find(instance.resolve(literal.atom()).index());
                                            const auto* projection = annotation ? std::get_if<datalog::WitnessAnnotation<LiftedTag>>(annotation) : nullptr;
                                            assert(projection && "A derived projection atom has a witness.");
                                            if (projection)
                                                recover_split_binding(definition, workspace, *projection);
                                        }
                                    });
    }

    template<typename Workspace, typename Callback>
    static void visit_witness_rule_instance(Workspace& workspace, const datalog::WitnessAnnotation<LiftedTag>& witness, Callback&& callback)
    {
        const auto rule_binding = urd::resolve(witness.rule_key(), *workspace.workspace_repository);
        const auto& const_rule_workspace =
            *workspace.const_workspace->engine.rules[static_cast<ygg::uint_t>(witness.rule_key().template get<formalism::Rule<LiftedTag>>().value)];
        auto binding = urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat> {};
        for (const auto object : rule_binding.template get<urd::index<formalism::Object>>())
            binding.push_back(object);
        auto grounder_context = formalism::GroundingContext { workspace.datalog_builder, *workspace.workspace_repository, binding };
        const auto instance = datalog::RuleInstance<LiftedTag>(const_rule_workspace.rule(), grounder_context);
        std::forward<Callback>(callback)(instance);
    }

    template<typename Workspace>
    static void print_summary(const Workspace& workspace, size_t verbosity)
    {
        if (verbosity < 1)
            return;

        std::cout << "[RPGHeuristic] Summary" << '\n';
        fmt::print(std::cout, "{}\n", workspace.statistics);
        datalog::print_rule_statistics(workspace.engine.rules);
    }

    template<typename Workspace>
    static void absorb_statistics(Workspace& workspace, const Workspace& worker)
    {
        workspace.statistics += worker.statistics;
        datalog::absorb_rule_statistics(workspace.engine.rules, worker.engine.rules);
    }
};

}

#endif
