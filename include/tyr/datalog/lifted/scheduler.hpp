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

#ifndef TYR_DATALOG_LIFTED_SCHEDULER_HPP_
#define TYR_DATALOG_LIFTED_SCHEDULER_HPP_

#include "tyr/datalog/cost_buckets.hpp"
#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/policies/annotation_concepts.hpp"
#include "tyr/datalog/policies/cost_concepts.hpp"
#include "tyr/datalog/policies/termination_concepts.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/analysis/listeners.hpp"
#include "tyr/formalism/datalog/analysis/stratification.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <cassert>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <yggdrasil/formatting/cista_formatters.hpp>

namespace tyr::datalog
{

class TypedRuleSchedulerStratum
{
public:
    TypedRuleSchedulerStratum(const formalism::analysis::RuleStratum<LiftedTag>& rules,
                              const formalism::analysis::TypedListenerStratum& listeners,
                              const formalism::Repository& context,
                              formalism::ProgramView<LiftedTag> program);

    void activate_all();

    void on_start_iteration() noexcept;

    template<formalism::FactKind F>
    void on_generate(urd::index<formalism::Predicate<F>> predicate)
    { m_active_predicates.template get<F>().insert(predicate); }

    void on_generate(urd::index<formalism::Function<formalism::FluentTag>> function);

    void on_finish_iteration();

    [[nodiscard]] const formalism::Repository& get_context() const noexcept { return *m_context; }

    [[nodiscard]] const urd::flat_vector<urd::index<formalism::Rule<LiftedTag>>>& get_rules() const noexcept { return *m_rules; }

    /// Active rules in index order (the dense set iterates in it): the rule processing order assigns
    /// program-repository rows (first-derivation order) that delta bitsets are indexed by, so it must
    /// be identical on every platform.
    [[nodiscard]] const urd::flat_vector<urd::index<formalism::Rule<LiftedTag>>>& get_active_rules() const noexcept { return m_sorted_active_rules; }

    [[nodiscard]] bool requires_full_enumeration(urd::index<formalism::Rule<LiftedTag>> rule) const noexcept { return m_full_enumeration_rules.contains(rule); }

private:
    void rebuild_sorted_active_rules();

    const formalism::analysis::RuleStratum<LiftedTag>* m_rules;
    const formalism::analysis::TypedListenerStratum* m_listeners;
    const formalism::Repository* m_context;

    /// The predicates of kind F with a fact committed in the iteration.
    template<typename F>
    using ActivePredicates = urd::Store<urd::set<urd::index<formalism::Predicate<F>>>, urd::dense>;

    MutableFamily<ActivePredicates> m_active_predicates;
    urd::Store<urd::set<urd::index<formalism::Function<formalism::FluentTag>>>, urd::dense> m_active_functions;
    urd::Store<urd::set<urd::index<formalism::Rule<LiftedTag>>>, urd::dense> m_active_rules;
    urd::Store<urd::set<urd::index<formalism::Rule<LiftedTag>>>, urd::dense> m_full_enumeration_rules;
    urd::flat_vector<urd::index<formalism::Rule<LiftedTag>>> m_sorted_active_rules;
};

template<>
class Scheduler<LiftedTag>
{
public:
    Scheduler(const formalism::analysis::RuleStratum<LiftedTag>& rules,
              const formalism::analysis::ListenerStratum& listeners,
              const formalism::Repository& context,
              formalism::ProgramView<LiftedTag> program);

    auto& rules() noexcept { return predicate_rules; }

    [[nodiscard]] const auto& rules() const noexcept { return predicate_rules; }

    template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
    void begin_stratum([[maybe_unused]] ProgramExecutionContext<LiftedTag, AP, TP, CP>& ctx)
    { activate_all(); }

    template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
    void begin_iteration(ProgramExecutionContext<LiftedTag, AP, TP, CP>& ctx)
    {
        on_start_iteration();
        ctx.out().delta_annotations().clear();
    }

    template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP>
    void notify_generated(const CostBuckets::Bucket& bucket, [[maybe_unused]] ProgramExecutionContext<LiftedTag, AP, TP, CP>& ctx)
    {
        boost::mp11::mp_for_each<MutableTags>(
            [&]<typename F>(F)
            {
                for (const auto fact : bucket.predicate.template get<F>())
                    activate(fact.template get<formalism::Predicate<F>>());
            });
    }

    void finish_iteration([[maybe_unused]] SchedulerIterationTrigger trigger)
    {
#ifdef TYR_ENABLE_SEMI_NAIVE
        on_finish_iteration();
#else
        if (trigger == SchedulerIterationTrigger::AnnotationImproved)
            on_finish_iteration();
        else
            activate_all();
#endif
    }

private:
    void activate_all();
    void on_start_iteration() noexcept;

    template<formalism::FactKind F>
    void activate(urd::index<formalism::Predicate<F>> predicate)
    { predicate_rules.on_generate(predicate); }

    void on_finish_iteration();

    TypedRuleSchedulerStratum predicate_rules;
};

urd::Store<urd::sequence<Scheduler<LiftedTag>>> create_schedulers(const formalism::analysis::RuleStrata<LiftedTag>& rules,
                                                                  const formalism::analysis::ListenerStrata& listeners,
                                                                  const formalism::Repository& context,
                                                                  formalism::ProgramView<LiftedTag> program);

}

#endif
