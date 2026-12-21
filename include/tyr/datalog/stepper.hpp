// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_STEPPER_HPP_
#define TYR_DATALOG_STEPPER_HPP_

#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/applicability_lifted.hpp"
#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/lifted/kckp/assignment_sets.hpp"
#include "tyr/datalog/lifted/kckp/consistency_graph.hpp"
#include "tyr/datalog/lifted/kckp/workspaces/program.hpp"
#include "tyr/datalog/lifted/kckp/workspaces/rule.hpp"
#include "tyr/datalog/lifted/workspaces/facts.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/grounding_context.hpp"

#include <cassert>
#include <span>
#include <stdexcept>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vefr/kckp/delta_kckp.hpp>
#include <vefr/kckp/kckp.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{

/// Evaluates single rules of a program over the facts its workspace holds, which the evaluation loaded or derived; a rule
/// need not be one the program's schedulers run. A rule's consistency graph of the facts is built on its first evaluation
/// after the workspace was reset (ProgramWorkspace::reset_evaluation), so the facts must not change in between.
template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
class Stepper<LiftedTag, AP, TP, CP>
{
public:
    explicit Stepper(ProgramWorkspace<LiftedTag, AP, TP, CP>& workspace) : m_workspace(&workspace) {}

    /// Calls `callback` with the objects of the remaining variables of `rule` for each binding that extends `prefix` (the
    /// objects of its first variables) and whose body holds in the facts. Inserts nothing. std::logic_error for a rule the
    /// program does not hold.
    template<typename Callback>
    void for_each_binding(formalism::RuleView<LiftedTag> rule, std::span<const urd::index<formalism::Object>> prefix, Callback callback)
    {
        auto& workspace = *m_workspace;
        const auto& const_workspace = *workspace.const_workspace;
        const auto [const_rule, rule_workspace] = rule_of(rule);

        const auto fact_sets = FactSets { const_workspace.facts.fact_sets, workspace.facts.fact_sets };
        const auto nullary_condition = const_rule->nullary_condition();
        if (!is_applicable(nullary_condition.template literals<formalism::StaticTag>(), fact_sets) || !is_dynamically_applicable(nullary_condition, fact_sets))
            return;

        auto& common = rule_workspace->common;
        if (common.kckp.iteration() == 0)
            common.initialize_iteration(AssignmentSets { const_workspace.engine.assignment_sets, workspace.engine.assignment_sets });

        const auto& graph = const_rule->static_consistency_graph().graph();
        if (!seed(graph, prefix))
            return;

        auto& worker = rule_workspace->worker;
        auto grounder = formalism::GroundingContext { worker.builder, *workspace.workspace_repository, worker.binding };
        const auto context = ApplicabilityContext { fact_sets, grounder };
        const auto condition = const_rule->conflicting_overapproximation_condition();
        auto& statistics = worker.solve.statistics;
        ++statistics.num_executions;
        common.kckp.for_each_clique(
            m_seed,
            [&]<typename Clique>(const Clique& clique)
            {
                worker.binding.resize(clique.size());
                for (ygg::uint_t p = 0; p < clique.size(); ++p)
                    worker.binding[p] = urd::index<formalism::Object>(graph.label(clique[p]));
                ++statistics.num_generated_rules;
                if (is_applicable(condition, context))
                    callback(std::span<const urd::index<formalism::Object>>(worker.binding.data(), worker.binding.size()).subspan(prefix.size()));
                else
                    ++statistics.num_rejected_rules;
            },
            worker.iteration.kckp_workspace);
    }

    /// Calls `callback` with the objects of the remaining variables of `rule` for each binding that extends `prefix` and is
    /// consistent with the rule's static consistency graph (the pairwise static constraints of its body), whatever the
    /// facts. std::logic_error for a rule the program does not hold.
    template<typename Callback>
    void for_each_static_binding(formalism::RuleView<LiftedTag> rule, std::span<const urd::index<formalism::Object>> prefix, Callback callback)
    {
        const auto [const_rule, rule_workspace] = rule_of(rule);
        const auto& graph = const_rule->static_consistency_graph().graph();
        if (!seed(graph, prefix))
            return;

        auto& scratch = rule_workspace->common.static_extension;
        vefr::kckp::KCKP(graph).for_each_compatible_extension(
            m_seed,
            scratch.kckp,
            [&](std::span<const urd::data<vefr::kckp::Vertex>> extension)
            {
                scratch.extension.clear();
                for (const auto vertex : extension)
                    scratch.extension.push_back(urd::index<formalism::Object>(graph.label(vertex)));
                callback(std::span<const urd::index<formalism::Object>>(scratch.extension.data(), scratch.extension.size()));
            });
    }

private:
    struct Rule
    {
        const ConstRuleWorkspace<LiftedTag>* const_rule;
        RuleWorkspace<LiftedTag>* rule_workspace;
    };

    Rule rule_of(formalism::RuleView<LiftedTag> rule)
    {
        auto& workspace = *m_workspace;
        const auto i = static_cast<ygg::uint_t>(rule.index().value);
        const auto& const_rule = workspace.const_workspace->engine.rules[i];
        auto& rule_workspace = workspace.engine.rules[i];
        if (!const_rule || !rule_workspace)
            throw std::logic_error("Stepper: the program does not hold the rule.");
        return Rule { &*const_rule, rule_workspace.get() };
    }

    /// Puts the vertices of the objects of `prefix`, of the graph's first parts, into the seed; false if one has none.
    bool seed(const vefr::kckp::Graph& graph, std::span<const urd::index<formalism::Object>> prefix)
    {
        assert(prefix.size() <= graph.num_parts());
        m_seed.clear();
        for (ygg::uint_t partition = 0; partition < prefix.size(); ++partition)
        {
            const auto vertex = graph.vertex(partition, static_cast<ygg::uint_t>(prefix[partition].value));
            // The object violates a unary static literal of the rule (one the seeding rule need not have, such as one of
            // an effect condition on an action variable): no binding extends the prefix.
            if (!vertex)
                return false;
            m_seed.push_back(*vertex);
        }
        return true;
    }

    ProgramWorkspace<LiftedTag, AP, TP, CP>* m_workspace;
    urd::Store<urd::sequence<urd::data<vefr::kckp::Vertex>>> m_seed;
};

template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
Stepper(ProgramWorkspace<LiftedTag, AP, TP, CP>&) -> Stepper<LiftedTag, AP, TP, CP>;

}

#endif
