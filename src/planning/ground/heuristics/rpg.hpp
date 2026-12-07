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

#ifndef TYR_SRC_PLANNING_GROUND_HEURISTICS_RPG_HPP_
#define TYR_SRC_PLANNING_GROUND_HEURISTICS_RPG_HPP_

#include "../../heuristics/rpg.hpp"
#include "tyr/datalog/ground/contexts/program.hpp"
#include "tyr/datalog/ground/rule_instance.hpp"
#include "tyr/datalog/ground/workspaces/program.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/ground/task.hpp"
#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/state_builder.hpp"

#include <optional>
#include <utility>

namespace tyr::planning::detail
{

template<>
struct RPGPolicy<GroundTag>
{
    using Action = formalism::ActionView<GroundTag>;

    template<typename Workspace>
    static std::optional<formalism::AtomView<GroundTag, formalism::FluentTag>>
    translate_cut_atom(const RPGDefinition<GroundTag>& definition, Workspace&, formalism::PredicateRowView<formalism::FluentTag> head)
    {
        // The head is a row of the task's: its atom, where the task has one.
        return find_ground_atom(head, *definition.task->get_repository());
    }

    template<typename Workspace>
    static void set_goal(RPGDefinition<GroundTag>& definition, Workspace& workspace, formalism::ConjunctiveConditionView<GroundTag> source_goal)
    { materialize_goal(definition, workspace, source_goal); }

    template<typename Workspace>
    static void begin_state_evaluation(const RPGDefinition<GroundTag>&, Workspace& workspace, formalism::ConjunctiveConditionView<GroundTag>)
    { workspace.clear_costs(); }

    static bool is_action_witness(const RPGDefinition<GroundTag>& definition, const datalog::WitnessAnnotation<GroundTag>& witness)
    { return definition.rpg_program.get_rule_to_action_mapping().contains(witness.get_rule_key()); }

    template<typename Workspace, typename Callback>
    static void
    for_each_action_binding(const RPGDefinition<GroundTag>& definition, Workspace&, const datalog::WitnessAnnotation<GroundTag>& witness, Callback callback)
    {
        const auto& mapping = definition.rpg_program.get_rule_to_action_mapping();
        if (const auto it = mapping.find(witness.get_rule_key()); it != mapping.end())
            for (const auto action : it->second)
                callback(detail::to_action_binding(action));
    }

    /// Ground programs are not split.
    static bool is_head_group_witness(const RPGDefinition<GroundTag>&, const datalog::WitnessAnnotation<GroundTag>&) noexcept { return false; }

    template<typename ActionBinding, typename Atom>
    static bool has_add_effect(ActionBinding, Atom) noexcept
    { return false; }

    template<typename Workspace, typename Callback>
    static void visit_witness_rule_instance(Workspace& workspace, const datalog::WitnessAnnotation<GroundTag>& witness, Callback&& callback)
    {
        const auto instance = datalog::RuleInstance<GroundTag>(urd::resolve(witness.get_rule_key(), workspace.const_workspace->program.context()));
        std::forward<Callback>(callback)(instance);
    }

    template<typename Workspace>
    static void print_summary(const Workspace&, size_t) noexcept
    {
    }

    template<typename Workspace>
    static void absorb_statistics(Workspace&, const Workspace&) noexcept
    {
    }
};

}

#endif
