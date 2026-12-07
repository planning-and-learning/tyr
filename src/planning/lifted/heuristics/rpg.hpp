/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_SRC_PLANNING_LIFTED_HEURISTICS_RPG_HPP_
#define TYR_SRC_PLANNING_LIFTED_HEURISTICS_RPG_HPP_

#include "../../heuristics/rpg.hpp"
#include "tyr/datalog/formatter.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/lifted/rule_instance.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/formalism/datalog/grounder.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/planning/lifted/task.hpp"
#include "tyr/formalism/unification/term_operations.hpp"
#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/state_builder.hpp"
#include "tyr/planning/state_data.hpp"
#include "tyr/planning/state_repository.hpp"
#include "tyr/planning/state_storage/policy.hpp"
#include "tyr/planning/task_utils.hpp"

#include <algorithm>
#include <cassert>
#include <deque>
#include <fmt/ostream.h>
#include <iostream>
#include <optional>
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
        auto& repository = *definition.task->get_repository();
        auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::FluentTag>>(workspace.planning_builder);
        urd::store(atom->row, urd::copy(head, repository, workspace.planning_builder));
        return repository.insert(*atom, workspace.planning_builder).first;
    }

    template<typename Workspace>
    static void set_goal(RPGDefinition<LiftedTag>&, Workspace&, formalism::ConjunctiveConditionView<GroundTag>) noexcept
    {
        // Lifted ground bindings live in the evaluation repository, which reset_evaluation()
        // clears. The goal is therefore materialized in begin_state_evaluation() after the reset.
    }

    template<typename Workspace>
    static void begin_state_evaluation(RPGDefinition<LiftedTag>& definition, Workspace& workspace, formalism::ConjunctiveConditionView<GroundTag> source_goal)
    {
        workspace.reset_evaluation();
        // Lifted ground bindings live in the evaluation repository and must be restored after it is cleared.
        materialize_goal(definition, workspace, source_goal);
    }

    static bool is_action_witness(const RPGDefinition<LiftedTag>& definition, const datalog::WitnessAnnotation<LiftedTag>& witness)
    { return definition.rpg_program.get_rule_to_action_mapping().contains(witness.get_rule_key().template get<formalism::Rule<LiftedTag>>()); }

    /// Grounds every action of the witness's rule with the binding the witness recovers.
    template<typename Workspace, typename Callback>
    static void for_each_action_binding(const RPGDefinition<LiftedTag>& definition,
                                        Workspace& workspace,
                                        const datalog::WitnessAnnotation<LiftedTag>& witness,
                                        Callback callback)
    {
        const auto& mapping = definition.rpg_program.get_rule_to_action_mapping();
        const auto it = mapping.find(witness.get_rule_key().template get<formalism::Rule<LiftedTag>>());
        if (it == mapping.end())
            return;

        auto grounder_context = formalism::GroundingContext { workspace.planning_builder, *definition.task->get_repository(), workspace.binding };
        workspace.binding.clear();
        auto recovered = false;
        const auto& origins = definition.rpg_program.get_rule_splitting().origins;
        if (const auto origin = origins.find(witness.get_rule_key().template get<formalism::Rule<LiftedTag>>()); origin != origins.end())
        {
            workspace.binding.resize(origin->second.num_source_variables);
            recover_split_binding(definition, workspace, witness);
            recovered = true;
        }
        if (!recovered)
        {
            const auto rule_binding = urd::resolve(witness.get_rule_key(), *workspace.workspace_repository);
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
        const auto& origin = definition.rpg_program.get_rule_splitting().origins.at(witness.get_rule_key().template get<formalism::Rule<LiftedTag>>());
        const auto rule_binding = urd::resolve(witness.get_rule_key(), *workspace.workspace_repository);
        auto position = static_cast<size_t>(0);
        for (const auto object : rule_binding.template get<urd::index<formalism::Object>>())
            workspace.binding[origin.source_positions[position++]] = object;

        const auto& projection_rules = definition.rpg_program.get_rule_splitting().projection_rules;
        visit_witness_rule_instance(workspace,
                                    witness,
                                    [&](const auto& instance)
                                    {
                                        for (const auto literal : instance.get_body().template get_literals<formalism::DerivedTag>())
                                        {
                                            if (!projection_rules.contains(literal.get_atom().get_predicate().index()))
                                                continue;
                                            const auto* annotation = workspace.annotations.find(instance.resolve(literal.get_atom()).index());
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
        const auto rule_binding = urd::resolve(witness.get_rule_key(), *workspace.workspace_repository);
        const auto& const_rule_workspace =
            *workspace.const_workspace->engine.rules[static_cast<ygg::uint_t>(witness.get_rule_key().template get<formalism::Rule<LiftedTag>>().value)];
        // Visits nest (extraction and binding recovery recurse from within the callback), so each depth has its own binding,
        // kept with its capacity for the next visit: visiting allocates only when it first reaches a depth.
        // ponytail: thread_local pool, a member of the workspace if visits ever move between threads mid-extraction.
        // A deque: growing it keeps the bindings of the enclosing visits in place.
        thread_local auto pool = std::deque<urd::flat_vector<urd::index<formalism::Object>>> {};
        thread_local auto depth = size_t { 0 };
        if (pool.size() <= depth)
            pool.resize(depth + 1);
        auto& binding = pool[depth];
        binding.clear();
        for (const auto object : rule_binding.template get<urd::index<formalism::Object>>())
            binding.push_back(object);
        auto grounder_context = formalism::GroundingContext { workspace.datalog_builder, *workspace.workspace_repository, binding };
        const auto instance = datalog::RuleInstance<LiftedTag>(const_rule_workspace.get_rule(), grounder_context);
        ++depth;
        struct Leave
        {
            size_t& depth;
            ~Leave() { --depth; }
        } leave { depth };
        std::forward<Callback>(callback)(instance);
    }

    /// Whether the witness instantiates one of several rules that an action rule was split into, each deriving some of its
    /// effects: the action the witness recovers need not be the one that another of them recovers for the same action.
    static bool is_head_group_witness(const RPGDefinition<LiftedTag>& definition, const datalog::WitnessAnnotation<LiftedTag>& witness)
    {
        return definition.rpg_program.get_rule_splitting().head_group_rules.contains(
            witness.get_rule_key().template get<formalism::Rule<LiftedTag>>());
    }

    /// Whether the action adds the atom: an effect of its schema, outside the conditional effects' own variables, grounds to it.
    static bool has_add_effect(formalism::ActionRowView action, formalism::PredicateRowView<formalism::FluentTag> atom)
    {
        const auto schema = action.get_relation();
        const auto objects = atom.template get<urd::index<formalism::Object>>();
        for (const auto cond_eff : schema.get_effects())
            for (const auto literal : cond_eff.get_effect().get_literals())
            {
                if (!literal.get_polarity() || literal.get_atom().get_predicate().index() != atom.get_relation().index())
                    continue;
                auto position = size_t { 0 };
                auto equal = true;
                for (const auto term : literal.get_atom().get_terms())
                {
                    const auto value = urd::as_member<formalism::Term>(term);
                    auto object = urd::index<formalism::Object> {};
                    if (formalism::unification::is_parameter(value))
                    {
                        const auto parameter = formalism::unification::get_parameter(value).value;
                        if (parameter >= schema.get_arity())
                        {
                            equal = false;  // A conditional effect's own variable.
                            break;
                        }
                        object = action.template resolve<formalism::Object>(parameter).index();
                    }
                    else
                        object = formalism::unification::get_object(value);
                    if (objects[position++] != object)
                    {
                        equal = false;
                        break;
                    }
                }
                if (equal)
                    return true;
            }
        return false;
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
