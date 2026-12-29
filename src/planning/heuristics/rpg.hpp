// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_HEURISTICS_RPG_HPP_
#define TYR_SRC_PLANNING_HEURISTICS_RPG_HPP_

#include "../program_statistics.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/ground/contexts/program.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/policies/annotation.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/annotation_types.hpp"
#include "tyr/datalog/policies/cost.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/datalog/rule_cost.hpp"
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
#include "tyr/formalism/insert_row.hpp"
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
#include "tyr/planning/heuristics/action_cost_policy.hpp"
#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/states/unextended_state_view.hpp"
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
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning::detail
{

template<TaskKind Kind>
struct RPGDefinition
{
    TaskPtr<Kind> task;
    RPGProgram<Kind> rpg_program;

    RPGDefinition(TaskPtr<Kind> task_, CostMode cost_mode, bool split_rules = false, bool positive_normal_form = false) :
        task(std::move(task_)),
        rpg_program(this->task->formalism_task(), cost_mode, split_rules, positive_normal_form)
    {
    }
};

template<TaskKind Kind>
struct RPGPolicy;

/// The positive fluent facts of `source_goal` (a goal set_goal gave; the task's is the program's), as a rule body
/// interned where the evaluation's rows are; for a program in positive normal form its derived literals and negated facts
/// too, the negated ones as the complements the program has.
template<TaskKind Kind, typename Workspace>
formalism::RuleBodyView<GroundTag>
materialize_goal(RPGDefinition<Kind>& definition, Workspace& workspace, formalism::ConjunctiveConditionView<GroundTag> source_goal)
{
    using FluentLiteral = urd::data<formalism::Literal<GroundTag, formalism::FluentTag>>;
    using DerivedLiteral = urd::data<formalism::Literal<GroundTag, formalism::DerivedTag>>;

    auto& destination = RPGPolicy<Kind>::evaluation_repository(definition, workspace);
    auto grounding_context = formalism::GroundingContext { workspace.datalog_builder, destination };
    auto condition = formalism::checkout<formalism::RuleBody<GroundTag>>(grounding_context.builder());

    for (const auto fact : source_goal.facts(formalism::PositiveTag {}))
    {
        const auto atom = fact.atom();
        if (!atom)
            continue;

        // The goal's atom, the task's: the program is a layer over the task's repository.
        urd::append(condition->fluent_literals, FluentLiteral(atom->index(), true));
    }
    if (const auto& negation = definition.rpg_program.negation())
    {
        for (const auto fact : source_goal.facts(formalism::NegativeTag {}))
            if (const auto atom = fact.atom())
                if (const auto it = negation->fluent_complements.find(atom->index()); it != negation->fluent_complements.end())
                    urd::append(condition->fluent_literals, FluentLiteral(it->second, true));
        for (const auto literal : source_goal.literals(formalism::DerivedTag {}))
            if (literal.polarity())
                urd::append(condition->derived_literals, DerivedLiteral(literal.atom().index(), true));
            else if (const auto it = negation->derived_complements.find(literal.atom().index()); it != negation->derived_complements.end())
                urd::append(condition->derived_literals, DerivedLiteral(it->second, true));
    }

    return grounding_context.destination().insert(*condition, grounding_context.builder()).first;
}

template<typename Derived,
         TaskKind Kind,
         datalog::AnnotationPolicyConcept<Kind> AP,
         datalog::TerminationPolicyConcept TP,
         datalog::RuleCostPolicyConcept<Kind> CP = datalog::RuleCostPolicy>
class RPGEvaluator
{
public:
    using Definition = RPGDefinition<Kind>;
    using Policy = RPGPolicy<Kind>;
    using Workspace = datalog::ProgramWorkspace<Kind, AP, TP, CP>;

    RPGEvaluator(TaskPtr<Kind> task, CostMode cost_mode = CostMode::UNIT, bool split_rules = true, bool positive_normal_form = false) :
        // h_max, h_add and FF aggregate over the minimal bindings of a rule, so splitting preserves them (LM-cut builds its own definition).
        RPGEvaluator(std::make_shared<Definition>(std::move(task), cost_mode, split_rules, positive_normal_form))
    {
    }

    explicit RPGEvaluator(std::shared_ptr<Definition> definition) :
        m_definition(std::move(definition)),
        m_source_goal(),
        m_workspace(m_definition->rpg_program.datalog_program(), AP {}, TP {}, make_cost_policy(*m_definition)),
        m_goal(m_definition->rpg_program.datalog_program().program().goal())
    {
    }

    RPGEvaluator(const RPGEvaluator& source) :
        m_definition(source.m_definition),
        m_source_goal(source.m_source_goal),
        m_workspace(m_definition->rpg_program.datalog_program(), AP {}, TP {}, make_cost_policy(*m_definition)),
        m_goal(m_definition->rpg_program.datalog_program().program().goal())
    {
        if (m_source_goal)
            install_goal(Policy::set_goal(*m_definition, m_workspace, *m_source_goal));
    }

    RPGEvaluator(RPGEvaluator&&) = delete;
    RPGEvaluator& operator=(const RPGEvaluator&) = delete;
    RPGEvaluator& operator=(RPGEvaluator&&) = delete;
    ~RPGEvaluator() = default;

    void set_goal(formalism::ConjunctiveConditionView<GroundTag> goal)
    {
        m_source_goal = goal;
        install_goal(Policy::set_goal(*m_definition, m_workspace, goal));
    }

    ygg::float_t evaluate(const ExtendedStateBuilderView<Kind>& state)
    {
        begin_state_evaluation();
        return evaluate_current_state(state);
    }

    fmt::format_context::iterator format_statistics(fmt::format_context& ctx) const { return format_summary(summarize(m_workspace), "RPGHeuristic", ctx); }

    void absorb_statistics(const RPGEvaluator& worker) { ::tyr::planning::absorb_statistics(m_workspace, worker.m_workspace); }

    const Task<Kind>& task() const noexcept { return *m_definition->task; }

protected:
    void begin_state_evaluation() { install_goal(Policy::begin_state_evaluation(*m_definition, m_workspace, m_source_goal)); }

    /// The goal this evaluation reaches: the program's, or the facts of the goal set_goal gave, materialized.
    [[nodiscard]] const std::optional<formalism::RuleBodyView<GroundTag>>& goal() const noexcept { return m_goal; }

    ygg::float_t evaluate_current_state(const ExtendedStateBuilderView<Kind>& state)
    {
        const auto& repository = *m_definition->task->repository();
        // LM-cut repeats this evaluation while retaining the current goal and cost overrides.
        m_workspace.facts.reset();
        const auto state_context = ExtendedStateContext<Kind> { *m_definition->task, state };
        insert_unextended_state(state_context, repository, AllStateInputs {}, m_workspace);
        if (const auto& negation = m_definition->rpg_program.negation())
        {
            auto& facts = m_workspace.facts.fact_sets.get(formalism::FluentTag {});
            for (const auto& [row, complement] : negation->fluent_rows)
                if (!datalog::contains(facts, row))
                    datalog::insert(facts, complement);
        }
        m_added_goals.clear();
        insert_relaxed_future(state_context,
                              m_definition->rpg_program.run_predicates(),
                              Policy::evaluation_repository(*m_definition, m_workspace),
                              m_workspace,
                              m_added_goals);
        assert(m_goal);  // set_goal() or begin_state_evaluation() materialized it
        m_workspace.tp.set_goals(*m_goal, m_added_goals);
        auto ctx = datalog::ProgramExecutionContext(m_workspace);
        datalog::compute_model(ctx);

        return datalog::goals_hold(*m_goal, m_added_goals, datalog::FactSets { m_workspace.const_workspace->facts.fact_sets, m_workspace.facts.fact_sets }) ?
                   static_cast<Derived&>(*this).compute_result(state) :
                   std::numeric_limits<ygg::float_t>::infinity();
    }

    ygg::float_t compute_result(const ExtendedStateBuilderView<Kind>&) const { return goal_cost(); }

    void set_action_binding_cost(formalism::ActionRowView action_binding, datalog::Cost cost)
        requires std::same_as<CP, ActionCostPolicy<Kind>>
    { m_workspace.cost_policy.set_cost(action_binding, cost); }

    template<formalism::FactKind F>
    [[nodiscard]] datalog::Cost predicate_cost(formalism::PredicateRowView<F> head) const noexcept
    {
        const auto* annotation = m_workspace.annotations.find(head.index());
        return annotation ? annotation->cost() : static_cast<datalog::Cost>(0);
    }

    /// The cheapest rule instance that derives the fact, which the evaluation reached; none for a fact of the state.
    template<formalism::FactKind F>
    [[nodiscard]] std::optional<datalog::WitnessAnnotation<Kind>> witness_of(formalism::PredicateRowView<F> fact) const
    {
        const auto* annotation = m_workspace.annotations.find(fact.index());
        return annotation ? annotation->witness() : std::nullopt;
    }

    /// Calls back the facts of the goal (not the added ones, for_each_added_goal).
    template<typename Callback>
    void for_each_goal_fact(Callback callback) const
    {
        if (!m_goal)
            return;
        boost::mp11::mp_for_each<datalog::MutableTags>(
            [&](auto kind)
            {
                for (const auto literal : m_goal->literals(kind))
                {
                    assert(literal.polarity());
                    callback(literal.atom().row());
                }
            });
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
            if (!annotation || annotation->cost() == std::numeric_limits<datalog::Cost>::max())
                reachable = false;
            else
                total = aggregate(total, annotation->cost());
        };
        for_each_goal_fact([&](const auto fact) { add(fact.index()); });
        for (const auto fact : m_added_goals)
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
        const auto& repository = Policy::evaluation_repository(*m_definition, m_workspace);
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
        auto& repository = Policy::evaluation_repository(*m_definition, m_workspace);
        return formalism::insert_row(run->second.ended, action_binding.values(), repository, m_workspace.datalog_builder);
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
                                                        for (const auto literal : instance.body().literals(F {}))
                                                            if (literal.polarity())
                                                                callback(instance.resolve(literal.atom()));
                                                    });
                                            });
    }

    /// The cost of the rule that the witness instantiates, in its binding.
    datalog::Cost rule_cost(const datalog::WitnessAnnotation<Kind>& witness)
    {
        const auto facts = datalog::FactSets { m_workspace.const_workspace->facts.fact_sets, m_workspace.facts.fact_sets };
        auto result = datalog::Cost { 0 };
        Policy::visit_witness_rule_instance(m_workspace,
                                            witness,
                                            [&](const auto& instance) { result = datalog::edge_cost(instance, facts); });
        return result;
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

    Workspace& workspace() noexcept { return m_workspace; }

    const Workspace& workspace() const noexcept { return m_workspace; }

private:
    std::shared_ptr<Definition> m_definition;
    std::optional<formalism::ConjunctiveConditionView<GroundTag>> m_source_goal;  ///< set_goal's; none: the program's goal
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
        if constexpr (std::same_as<CP, ActionCostPolicy<Kind>>)
            return CP(definition.rpg_program.rule_to_action_mapping(), *definition.task->repository());
        else
            return CP {};
    }
};

/// An evaluator that stops at the goal and knows the cheapest rule instance that derives each fact.
template<typename Derived, TaskKind Kind, typename Aggregation>
using MinCostEvaluator = RPGEvaluator<Derived, Kind, datalog::MinCostAnnotationPolicy<Aggregation>, datalog::TerminationPolicy>;

/// An evaluator of h^max that runs to the fixpoint and knows every rule instance that derives a fact (for_each_achiever).
template<typename Derived, TaskKind Kind>
using AchieverEvaluator = RPGEvaluator<Derived,
                                       Kind,
                                       datalog::MinCostAnnotationWithAchieversPolicy<Kind, datalog::MaxAggregation>,
                                       datalog::NoTerminationPolicy,
                                       ActionCostPolicy<Kind>>;

}

#endif
