// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_GROUND_HEURISTICS_RPG_HPP_
#define TYR_SRC_PLANNING_GROUND_HEURISTICS_RPG_HPP_

#include "../rpg.hpp"
#include "tyr/datalog/ground/contexts/program.hpp"
#include "tyr/datalog/ground/rule_instance.hpp"
#include "tyr/datalog/ground/workspaces/program.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/tasks/ground/task.hpp"

#include <optional>
#include <utility>

namespace tyr::planning::detail
{

template<>
struct RPGPolicy<GroundTag>
{
    using Action = formalism::ActionVariantView<GroundTag>;

    template<typename Workspace>
    static std::optional<formalism::AtomView<GroundTag, formalism::FluentTag>>
    translate_cut_atom(const RPGDefinition<GroundTag>& definition, Workspace&, formalism::PredicateRowView<formalism::FluentTag> head)
    {
        // The head is a row of the task's: its atom, where the task has one.
        auto atom = urd::data<formalism::Atom<GroundTag, formalism::FluentTag>>(head.index());
        return definition.task->repository()->find(atom);
    }

    template<typename Workspace>
    static std::optional<formalism::RuleBodyView<GroundTag>>
    set_goal(RPGDefinition<GroundTag>& definition, Workspace& workspace, formalism::ConjunctiveConditionView<GroundTag> source_goal)
    { return materialize_goal(definition, workspace, source_goal); }

    template<typename Workspace>
    static std::optional<formalism::RuleBodyView<GroundTag>>
    begin_state_evaluation(const RPGDefinition<GroundTag>&, Workspace& workspace, formalism::ConjunctiveConditionView<GroundTag>)
    {
        // The goal set_goal materialized stays.
        workspace.clear_costs();
        return std::nullopt;
    }

    static bool is_action_witness(const RPGDefinition<GroundTag>& definition, const datalog::WitnessAnnotation<GroundTag>& witness)
    { return definition.rpg_program.rule_to_action_mapping().contains(witness.rule_key()); }

    /// Calls back the binding of every action `mapping` (one of the program's) maps the witness's rule to.
    template<typename Workspace, typename Callback>
    static void for_each_action_binding(const RPGDefinition<GroundTag>& definition,
                                        const RPGProgram<GroundTag>::RuleToActionMapping& mapping,
                                        Workspace&,
                                        const datalog::WitnessAnnotation<GroundTag>& witness,
                                        Callback callback)
    {
        if (const auto it = mapping.find(witness.rule_key()); it != mapping.end())
            for (const auto action : it->second)
                callback(detail::to_action_binding(action, *definition.task->repository()));
    }

    template<typename Workspace, typename Callback>
    static void visit_witness_rule_instance(Workspace& workspace, const datalog::WitnessAnnotation<GroundTag>& witness, Callback&& callback)
    {
        const auto instance = datalog::RuleInstance<GroundTag>(urd::resolve(witness.rule_key(), workspace.const_workspace->program.context()));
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
