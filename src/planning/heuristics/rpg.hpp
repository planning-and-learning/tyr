// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_HEURISTICS_RPG_HPP_
#define TYR_SRC_PLANNING_HEURISTICS_RPG_HPP_

#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/ground/contexts/program.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/datalog/solver.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/grounding_context.hpp"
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
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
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
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/states/state_view.hpp"
#include "tyr/planning/tasks/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <boost/mp11.hpp>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/execution/onetbb.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning::detail
{

template<TaskKind Kind>
struct RPGDefinition
{
    TaskPtr<Kind> task;
    RPGProgram<Kind> rpg_program;

    RPGDefinition(TaskPtr<Kind> task_, CostMode cost_mode, bool split_rules = false) :
        task(std::move(task_)),
        rpg_program(this->task->formalism_task(), cost_mode, split_rules)
    {
    }
};

template<TaskKind Kind>
struct RPGPolicy;

/// A ground action's binding, read through `repository` (the task's layer: as a lifted action's binding, grounded there).
inline formalism::ActionRowView to_action_binding(formalism::ActionVariantView<GroundTag> action, const formalism::Repository& repository)
{ return urd::resolve(formalism::row_of(action).index(), repository); }

/// The repository an evaluation interns its ground rows in: a ground program's own, a lifted workspace's.
template<TaskKind Kind, typename Workspace>
formalism::Repository& evaluation_repository(RPGDefinition<Kind>& definition, Workspace& workspace)
{
    if constexpr (std::same_as<Kind, GroundTag>)
        return definition.rpg_program.datalog_program().program_repository();
    else
        return *workspace.workspace_repository;
}

/// The positive fluent facts of `source_goal`, as a rule body interned where the evaluation's rows are.
template<TaskKind Kind, typename Workspace>
formalism::RuleBodyView<GroundTag>
materialize_goal(RPGDefinition<Kind>& definition, Workspace& workspace, formalism::ConjunctiveConditionView<GroundTag> source_goal)
{
    auto& destination = evaluation_repository(definition, workspace);
    auto grounding_context = formalism::GroundingContext { workspace.datalog_builder, destination };
    auto condition = formalism::checkout<formalism::RuleBody<GroundTag>>(grounding_context.builder());

    for (const auto fact : source_goal.template facts<formalism::PositiveTag>())
    {
        const auto atom = fact.atom();
        if (!atom)
            continue;

        auto literal = formalism::checkout<formalism::Literal<GroundTag, formalism::FluentTag>>(grounding_context.builder());
        // The goal's atom, the task's: the program is a layer over the task's repository.
        literal->atom = *atom;
        literal->polarity = true;
        urd::append(condition->fluent_literals, grounding_context.destination().insert(*literal, grounding_context.builder()).first);
    }

    return grounding_context.destination().insert(*condition, grounding_context.builder()).first;
}

template<typename Derived,
         TaskKind Kind,
         datalog::AnnotationPolicyConcept AP,
         datalog::TerminationPolicyConcept TP,
         datalog::RuleCostPolicyConcept CP = datalog::RuleCostPolicy>
class RPGEvaluator
{
public:
    using Definition = RPGDefinition<Kind>;
    using Policy = RPGPolicy<Kind>;
    using Workspace = datalog::ProgramWorkspace<Kind, AP, TP, CP>;

    RPGEvaluator(TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context, CostMode cost_mode = CostMode::UNIT, bool split_rules = true) :
        // h_max, h_add and FF aggregate over the minimal bindings of a rule, so splitting preserves them (LM-cut builds its own definition).
        RPGEvaluator(std::make_shared<Definition>(std::move(task), cost_mode, split_rules), std::move(execution_context))
    {
    }

    RPGEvaluator(std::shared_ptr<Definition> definition, ygg::ExecutionContextPtr execution_context) :
        m_definition(std::move(definition)),
        m_execution_context(std::move(execution_context)),
        m_source_goal(m_definition->task->task().goal()),
        m_workspace(m_definition->rpg_program.datalog_program(), AP {}, TP {}, make_cost_policy(*m_definition))
    { install_goal(Policy::set_goal(*m_definition, m_workspace, m_source_goal)); }

    RPGEvaluator(const RPGEvaluator& source, ygg::ExecutionContextPtr execution_context) :
        m_definition(source.m_definition),
        m_execution_context(std::move(execution_context)),
        m_source_goal(source.m_source_goal),
        m_workspace(m_definition->rpg_program.datalog_program(), AP {}, TP {}, make_cost_policy(*m_definition))
    { install_goal(Policy::set_goal(*m_definition, m_workspace, m_source_goal)); }

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
    {
        m_source_goal = goal;
        install_goal(Policy::set_goal(*m_definition, m_workspace, m_source_goal));
    }

    template<typename V>
    ygg::float_t evaluate(const V& state)
    {
        begin_state_evaluation();
        return evaluate_current_state(state);
    }

    void print_summary(size_t verbosity) const { Policy::print_summary(m_workspace, verbosity); }

    void absorb_statistics(const RPGEvaluator& worker) { Policy::absorb_statistics(m_workspace, worker.m_workspace); }

protected:
    void begin_state_evaluation() { install_goal(Policy::begin_state_evaluation(*m_definition, m_workspace, m_source_goal)); }

    /// The goal this evaluation reaches (the source goal's facts, materialized); none before the first.
    [[nodiscard]] const std::optional<formalism::RuleBodyView<GroundTag>>& goal() const noexcept { return m_goal; }

    template<typename V>
    ygg::float_t evaluate_current_state(const V& state)
    {
        const auto& repository = *m_definition->task->repository();
        // LM-cut repeats this evaluation while retaining the current goal and cost overrides.
        m_workspace.facts.reset();
        const auto state_context = StateContext<Kind> { *m_definition->task, state };
        insert_unextended_state(state_context, repository, AllStateInputs {}, m_workspace);
        m_added_goals.clear();
        insert_relaxed_future(state_context, m_definition->rpg_program.run_predicates(), evaluation_repository(*m_definition, m_workspace), m_workspace, m_added_goals);
        assert(m_goal);  // set_goal() or begin_state_evaluation() materialized it
        m_workspace.tp.set_goals(*m_goal, m_added_goals);
        auto ctx = datalog::ProgramExecutionContext(m_workspace);
        datalog::execute_model(ctx, *m_execution_context);

        return datalog::goals_hold(*m_goal, m_added_goals, datalog::FactSets { m_workspace.const_workspace->facts.fact_sets, m_workspace.facts.fact_sets }) ?
                   static_cast<Derived&>(*this).compute_result(state) :
                   std::numeric_limits<ygg::float_t>::infinity();
    }

    template<typename V>
    ygg::float_t compute_result(const V&) const
    { return goal_cost(); }

    void set_action_binding_cost(formalism::ActionRowView action_binding, datalog::Cost cost)
        requires std::same_as<CP, datalog::RuleCostOverridePolicy<Kind>>
    { m_workspace.cost_policy.set_action_cost(action_binding, cost); }

    template<formalism::FactKind F>
    [[nodiscard]] datalog::Cost predicate_cost(formalism::PredicateRowView<F> head) const noexcept
    {
        const auto* annotation = m_workspace.annotations.find(head.index());
        return annotation ? datalog::cost(*annotation) : static_cast<datalog::Cost>(0);
    }

    /// The goals' costs (the goal's and the added ones, insert_relaxed_future) under AP's aggregation;
    /// the maximum cost where one is unreached.
    [[nodiscard]] datalog::Cost goal_cost() const
    {
        using Aggregation = typename AP::Aggregation;
        const auto aggregate = Aggregation {};
        auto total = Aggregation::identity();
        auto reachable = true;
        const auto add = [&](const auto fact)
        {
            const auto* annotation = m_workspace.annotations.find(fact);
            if (!annotation || datalog::cost(*annotation) == std::numeric_limits<datalog::Cost>::max())
                reachable = false;
            else
                total = aggregate(total, datalog::cost(*annotation));
        };
        if (m_goal)
            boost::mp11::mp_for_each<datalog::MutableTags>(
                [&]<typename F>(F)
                {
                    for (const auto literal : m_goal->template literals<F>())
                        if (reachable)
                            add(literal.atom().row().index());
                });
        for (const auto fact : m_added_goals)
            if (reachable)
                add(fact);
        return reachable ? total : std::numeric_limits<datalog::Cost>::max();
    }

    /// Whether the witness instantiates an action rule.
    [[nodiscard]] bool is_action_witness(const datalog::WitnessAnnotation<Kind>& witness) const { return Policy::is_action_witness(*m_definition, witness); }

    /// Calls back the binding of every action whose rule the witness instantiates; identical relaxed rules share one rule.
    template<typename Callback>
    void for_each_action_binding(const datalog::WitnessAnnotation<Kind>& witness, Callback callback)
    { Policy::for_each_action_binding(*m_definition, m_definition->rpg_program.rule_to_action_mapping(), m_workspace, witness, callback); }

    /// Calls back each goal fact the evaluation added (its running actions' ended facts), read where it is interned.
    template<typename Callback>
    void for_each_added_goal(Callback callback)
    {
        const auto& repository = evaluation_repository(*m_definition, m_workspace);
        for (const auto fact : m_added_goals)
            callback(urd::resolve(fact, repository));
    }

    /// The ended fact of `action_binding` (RunPredicates), interned where the evaluation's rows are; none for an
    /// instantaneous action.
    std::optional<formalism::PredicateRowView<formalism::FluentTag>> ended_fact(formalism::ActionRowView action_binding)
    {
        const auto& run_predicates = m_definition->rpg_program.run_predicates();
        const auto run = run_predicates.find(action_binding.relation().index());
        if (run == run_predicates.end())
            return std::nullopt;
        auto& repository = evaluation_repository(*m_definition, m_workspace);
        return urd::resolve(binding_row(run->second.ended, action_binding, m_workspace.datalog_builder, repository), repository);
    }

    /// Calls back the binding of every durative action whose end's rule the witness instantiates.
    template<typename Callback>
    void for_each_end_binding(const datalog::WitnessAnnotation<Kind>& witness, Callback callback)
    { Policy::for_each_action_binding(*m_definition, m_definition->rpg_program.rule_to_end_mapping(), m_workspace, witness, callback); }

    /// The binding of one action whose rule the witness instantiates, if any.
    std::optional<formalism::ActionRowView> action_binding(const datalog::WitnessAnnotation<Kind>& witness)
    {
        auto result = std::optional<formalism::ActionRowView> {};
        for_each_action_binding(witness,
                                [&](const auto action_binding)
                                {
                                    if (!result)
                                        result = action_binding;
                                });
        return result;
    }

    void append_planning_cut_frontier_atom(formalism::PredicateRowView<formalism::FluentTag> head,
                                           formalism::AtomViewList<GroundTag, formalism::FluentTag>& atoms)
    {
        if (const auto atom = Policy::translate_cut_atom(*m_definition, m_workspace, head))
            atoms.push_back(*atom);
    }

    /// Calls back the positive preconditions of every mutable kind of the witness's rule instance: fluent atoms, and
    /// derived ones (the atoms of split rules' projections). The instance is visited once.
    template<typename Callback>
    void for_each_witness_precondition(const datalog::WitnessAnnotation<Kind>& witness, Callback callback)
    {
        Policy::visit_witness_rule_instance(m_workspace,
                                            witness,
                                            [&](const auto& instance)
                                            {
                                                boost::mp11::mp_for_each<datalog::MutableTags>(
                                                    [&]<typename F>(F)
                                                    {
                                                        for (const auto literal : instance.body().template literals<F>())
                                                            if (literal.polarity())
                                                                callback(instance.resolve(literal.atom()));
                                                    });
                                            });
    }

    template<formalism::FactKind F, typename Callback>
    void for_each_achiever(formalism::PredicateRowView<F> head, Callback callback)
        requires AP::records_propositional_achievers
    {
        const auto* achievers = m_workspace.annotation_policy.find_achievers(head.index());
        if (!achievers)
            return;

        for (const auto& achiever : *achievers)
            callback(achiever);
    }

    const Task<Kind>& task() const noexcept { return *m_definition->task; }

    Workspace& workspace() noexcept { return m_workspace; }

    const Workspace& workspace() const noexcept { return m_workspace; }

private:
    std::shared_ptr<Definition> m_definition;
    ygg::ExecutionContextPtr m_execution_context;
    formalism::ConjunctiveConditionView<GroundTag> m_source_goal;
    Workspace m_workspace;
    std::optional<formalism::RuleBodyView<GroundTag>> m_goal;
    datalog::AddedGoals m_added_goals;  ///< The open actions' ended facts (insert_relaxed_future).

    /// Makes `goal` (a materialized one, if the policy made one) the evaluation's goal.
    void install_goal(std::optional<formalism::RuleBodyView<GroundTag>> goal)
    {
        if (goal)
            m_goal = goal;
    }

    static CP make_cost_policy(const Definition& definition)
    {
        if constexpr (std::same_as<CP, datalog::RuleCostOverridePolicy<Kind>>)
            return CP(definition.rpg_program.rule_to_action_mapping(), *definition.task->repository());
        else
            return CP {};
    }
};

}

#endif
