// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_GROUND_SCHEDULER_HPP_
#define TYR_DATALOG_GROUND_SCHEDULER_HPP_

#include "tyr/datalog/applicability.hpp"
#include "tyr/datalog/cost_buckets.hpp"
#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/ground/workspaces/rule.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/formalism/datalog/analysis/stratification.hpp"
#include "tyr/formalism/repository.hpp"

#include <algorithm>
#include <boost/mp11.hpp>
#include <cassert>
#include <concepts>
#include <cstddef>
#include <limits>
#include <optional>
#include <tuple>
#include <urd/elements/flat_containers.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/core/family.hpp>

namespace tyr::datalog
{

struct GroundQueueStatistics
{
    ygg::uint_t num_rules_fired = 0;
    ygg::uint_t num_facts_derived = 0;
};

/// How a rule's support takes in a committed condition under annotation policy AP: AP's aggregation (max, sum) of its
/// cost; without annotations a rule has no cost, and its support stays where it starts.
template<typename AP>
auto support_aggregation()
{
    if constexpr (AP::stores_annotations)
        return typename AP::Aggregation {};
    else
        return [](Cost support, Cost) { return support; };
}

/// Where a rule's support starts under annotation policy AP: its aggregation's identity.
template<typename AP>
Cost support_start()
{
    if constexpr (AP::stores_annotations)
        return AP::Aggregation::identity();
    else
        return static_cast<Cost>(0);
}

template<>
class Scheduler<GroundTag>
{
public:
    /// What a run starts from is computed once here, by rule: the number of its conditions (fluent and derived literals of
    /// either polarity and numeric constraints), the rules without any, the rules with numeric constraints, and by stratum
    /// the negative literals of its rules.
    Scheduler(formalism::ProgramView<GroundTag> program, const formalism::analysis::RuleStrata<GroundTag>& strata) : m_program(program)
    {
        const auto rules = program.rules();
        const auto num_slots = formalism::rule_index_bound(rules);
        m_states.resize(num_slots);
        m_conditions.resize(num_slots);
        m_rules.resize(num_slots);
        for (const auto rule : rules)
        {
            const auto rule_index = rule.index().value;
            m_rules[rule_index] = rule;
            const auto body = rule.body();
            const auto numeric_constraints = body.numeric_constraints().size();
            auto num_literals = size_t { 0 };
            boost::mp11::mp_for_each<MutableTags>([&]<typename F>(F) { num_literals += body.literals(F {}).size(); });
            m_conditions[rule_index] = static_cast<ygg::uint_t>(num_literals + numeric_constraints);
            if (numeric_constraints != 0)
                m_numeric_rules.push_back(NumericRule { rule, {} });
            if (m_conditions[rule_index] == 0)
                m_unconditional_rules.push_back(rule.index());
        }
        m_negative_conditions.resize(strata.data.size());
        for (ygg::uint_t stratum = 0; stratum < strata.data.size(); ++stratum)
            for (const auto rule : strata.data[stratum])
                m_negative_conditions[stratum].for_each_tag(
                    [&](auto kind, auto& conditions)
                    {
                        for (const auto literal : m_rules[rule.value].body().literals(kind))
                            if (!literal.polarity())
                                conditions.push_back({ rule, literal.atom().row().index() });
                    });
    }

    /// Back to no condition holding, in time linear in the rules (a copy of their condition counts, no reads of the
    /// program), each rule's support at `start` (its aggregation's identity); the context then satisfies the conditions
    /// its facts meet (satisfy).
    void reset(Cost start)
    {
        m_statistics = {};
        for (ygg::uint_t rule_index = 0; rule_index < m_conditions.size(); ++rule_index)
        {
            m_states[rule_index].unsatisfied_count = m_conditions[rule_index];
            m_states[rule_index].support = start;
        }
        for (auto& numeric_rule : m_numeric_rules)
            numeric_rule.satisfied_constraints.clear();
        m_ready.clear();
        for (const auto rule : m_unconditional_rules)
            m_ready.insert(rule);
        m_next_stratum = 0;
    }

    /// Moves on to the next stratum, if any: begin_stratum then satisfies its rules' negative literals that hold.
    bool next_stratum() noexcept
    {
        if (m_next_stratum == m_negative_conditions.size())
            return false;
        m_stratum = m_next_stratum++;
        return true;
    }

    /// One condition of `rule` holds, of cost `cost`, aggregated into its support by `aggregate`: a fact of its body is
    /// committed (or given before the run). A rule whose conditions all hold is ready: it fires with its support.
    template<typename Aggregate>
    void satisfy(urd::index<formalism::Rule<GroundTag>> rule, Cost cost, const Aggregate& aggregate)
    {
        auto& state = m_states[rule.value];
        assert(state.unsatisfied_count > 0);
        state.support = aggregate(state.support, cost);
        if (--state.unsatisfied_count == 0)
            m_ready.insert(rule);
    }

    /// The rules whose conditions all hold and that have not fired yet, in program order (their indices'): the solver
    /// fires and empties them. Equally cheap achievers are offered in that order, so that the first, the witness, is the
    /// same wherever the facts that made them ready came from (a cost bucket hands its facts out in a hash set's order).
    auto& ready() noexcept { return m_ready; }

    /// The rule of an index of the program.
    [[nodiscard]] formalism::RuleView<GroundTag> rule(urd::index<formalism::Rule<GroundTag>> index) const noexcept { return m_rules[index.value]; }

    /// The cost a ready rule fires with: the aggregate of its conditions' costs.
    [[nodiscard]] Cost support(urd::index<formalism::Rule<GroundTag>> rule) const noexcept { return m_states[rule.value].support; }

    template<AnnotationPolicyConcept<GroundTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<GroundTag> CP>
    void begin_stratum(ProgramExecutionContext<GroundTag, AP, TP, CP>& ctx);

    template<AnnotationPolicyConcept<GroundTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<GroundTag> CP>
    void begin_iteration([[maybe_unused]] ProgramExecutionContext<GroundTag, AP, TP, CP>& ctx) noexcept
    {
    }

    void finish_iteration() noexcept {}

    template<AnnotationPolicyConcept<GroundTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<GroundTag> CP>
    void notify_generated(const CostBuckets::Bucket& bucket, ProgramExecutionContext<GroundTag, AP, TP, CP>& ctx);

    [[nodiscard]] const RuleStates& states() const noexcept { return m_states; }

    GroundQueueStatistics& statistics() noexcept { return m_statistics; }

    [[nodiscard]] const GroundQueueStatistics& statistics() const noexcept { return m_statistics; }

private:
    struct NumericRule
    {
        formalism::RuleView<GroundTag> rule;
        /// The positions of its numeric constraints that hold.
        urd::Set<ygg::uint_t, urd::dense> satisfied_constraints;
    };

    template<formalism::FactKind F, AnnotationPolicyConcept<GroundTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<GroundTag> CP>
    void notify_predicate_generated(formalism::PredicateRowKey<F> fact, ProgramExecutionContext<GroundTag, AP, TP, CP>& ctx);

    template<AnnotationPolicyConcept<GroundTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<GroundTag> CP>
    void update_numeric_constraint_satisfaction(NumericRule& numeric_rule, ProgramExecutionContext<GroundTag, AP, TP, CP>& ctx);

    template<formalism::FactKind F, AnnotationPolicyConcept<GroundTag> AP, TerminationPolicyConcept TP, RuleCostPolicyConcept<GroundTag> CP>
    void notify_predicate_generated_for(formalism::PredicateRowKey<F> fact, ProgramExecutionContext<GroundTag, AP, TP, CP>& ctx);

    /// A fact that must not hold for the rule to fire, a negative literal of its body.
    template<formalism::FactKind F>
    struct NegativeCondition
    {
        urd::index<formalism::Rule<GroundTag>> rule;
        formalism::PredicateRowKey<F> fact;
    };

    template<typename F>
    using NegativeConditions = urd::Sequence<NegativeCondition<F>>;

    /// Rule indices, iterated in their order (a dense set, cleared by the words it touched).
    using RuleIndices = urd::Set<urd::index<formalism::Rule<GroundTag>>, urd::dense, urd::sorted, urd::proportional_clear>;

    formalism::ProgramView<GroundTag> m_program;
    RuleStates m_states;
    /// By rule: the number of its conditions, fluent and derived literals and numeric constraints.
    urd::Sequence<ygg::uint_t> m_conditions;
    urd::Sequence<urd::index<formalism::Rule<GroundTag>>> m_unconditional_rules;
    urd::Sequence<NumericRule> m_numeric_rules;
    /// By stratum: the negative literals of its rules. A negative literal reads a relation of a lower stratum, final when
    /// the stratum begins: it is satisfied then or never.
    urd::Sequence<MutableFamily<NegativeConditions>> m_negative_conditions;
    std::size_t m_stratum = 0;
    std::size_t m_next_stratum = 0;
    /// By rule index: its rule.
    urd::Sequence<formalism::RuleView<GroundTag>> m_rules;
    /// The rules whose conditions all hold and that have not fired yet.
    RuleIndices m_ready;
    GroundQueueStatistics m_statistics;
};

}

#endif
