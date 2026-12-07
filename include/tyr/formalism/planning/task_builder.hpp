// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TASK_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_TASK_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/conjunctive_condition_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/function_term_value_builder.hpp"
#include "tyr/formalism/object_builder.hpp"
#include "tyr/formalism/planning/action_variant_builder.hpp"
#include "tyr/formalism/planning/axiom_builder.hpp"
#include "tyr/formalism/planning/domain_builder.hpp"
#include "tyr/formalism/planning/durative_action_builder.hpp"
#include "tyr/formalism/planning/fdr_fact_builder.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_variable_builder.hpp"
#include "tyr/formalism/planning/metric_builder.hpp"
#include "tyr/formalism/planning/task_data.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_builder.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// The builder of Task: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::Task<::tyr::LiftedTag>, C>
{
    urd::key<::tyr::formalism::Task<::tyr::LiftedTag>> index;
    urd::flat_string name;
    urd::Store<urd::sequence<::tyr::formalism::RequirementKind>> requirements;
    urd::child<::tyr::formalism::Domain, C> domain;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>, C>>> derived_predicates;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Object, C>>> objects;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>>> static_atoms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> fluent_atoms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>>> static_fterm_values;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> fluent_fterm_values;
    std::optional<urd::child<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>, C>> total_cost_fterm_value;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>, C> goal;
    std::optional<urd::child<::tyr::formalism::Metric, C>> metric;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Axiom<::tyr::LiftedTag>, C>>> axioms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::TimedLiteral, C>>> timed_literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::InitialOutcome, C>>> initial_outcomes;
    std::optional<ygg::float_t> goal_reward;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &builder::name>,
                           urd::field<"requirements", &builder::requirements>,
                           urd::field<"domain", &builder::domain>,
                           urd::field<"derived_predicates", &builder::derived_predicates>,
                           urd::field<"objects", &builder::objects>,
                           urd::field<"static_atoms", &builder::static_atoms>,
                           urd::field<"fluent_atoms", &builder::fluent_atoms>,
                           urd::field<"static_fterm_values", &builder::static_fterm_values>,
                           urd::field<"fluent_fterm_values", &builder::fluent_fterm_values>,
                           urd::field<"total_cost_fterm_value", &builder::total_cost_fterm_value>,
                           urd::field<"goal", &builder::goal>,
                           urd::field<"metric", &builder::metric>,
                           urd::field<"axioms", &builder::axioms>,
                           urd::field<"timed_literals", &builder::timed_literals>,
                           urd::field<"initial_outcomes", &builder::initial_outcomes>,
                           urd::field<"goal_reward", &builder::goal_reward>> {};
    }
};

/// The builder of Task: its record's members, each the counterpart of its record's.
template<typename C>
struct builder<::tyr::formalism::Task<::tyr::GroundTag>, C>
{
    urd::key<::tyr::formalism::Task<::tyr::GroundTag>> index;
    urd::flat_string name;
    urd::Store<urd::sequence<::tyr::formalism::RequirementKind>> requirements;
    urd::child<::tyr::formalism::Domain, C> domain;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>, C>>> derived_predicates;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Object, C>>> objects;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>>> static_atoms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> fluent_atoms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>, C>>> derived_atoms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>>> static_fterm_values;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> fluent_fterm_values;
    std::optional<urd::child<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>, C>> total_cost_fterm_value;
    urd::child<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>, C> goal;
    std::optional<urd::child<::tyr::formalism::Metric, C>> metric;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Axiom<::tyr::LiftedTag>, C>>> axioms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::TimedLiteral, C>>> timed_literals;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::InitialOutcome, C>>> initial_outcomes;
    std::optional<ygg::float_t> goal_reward;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>, C>>> fluent_variables;
    urd::Store<urd::sequence<urd::builder<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>, C>>> fluent_facts;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::ActionVariant<::tyr::GroundTag>, C>>> ground_actions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>, C>>> deterministic_ground_actions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::NondeterministicTag>, C>>> nondeterministic_ground_actions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::ProbabilisticTag>, C>>> probabilistic_ground_actions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::GeneralTag>, C>>> general_ground_actions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::DeterministicTag>, C>>> deterministic_ground_durative_actions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::NondeterministicTag>, C>>>
        nondeterministic_ground_durative_actions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::ProbabilisticTag>, C>>> probabilistic_ground_durative_actions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::GeneralTag>, C>>> general_ground_durative_actions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Axiom<::tyr::GroundTag>, C>>> ground_axioms;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &builder::name>,
                           urd::field<"requirements", &builder::requirements>,
                           urd::field<"domain", &builder::domain>,
                           urd::field<"derived_predicates", &builder::derived_predicates>,
                           urd::field<"objects", &builder::objects>,
                           urd::field<"static_atoms", &builder::static_atoms>,
                           urd::field<"fluent_atoms", &builder::fluent_atoms>,
                           urd::field<"derived_atoms", &builder::derived_atoms>,
                           urd::field<"static_fterm_values", &builder::static_fterm_values>,
                           urd::field<"fluent_fterm_values", &builder::fluent_fterm_values>,
                           urd::field<"total_cost_fterm_value", &builder::total_cost_fterm_value>,
                           urd::field<"goal", &builder::goal>,
                           urd::field<"metric", &builder::metric>,
                           urd::field<"axioms", &builder::axioms>,
                           urd::field<"timed_literals", &builder::timed_literals>,
                           urd::field<"initial_outcomes", &builder::initial_outcomes>,
                           urd::field<"goal_reward", &builder::goal_reward>,
                           urd::field<"fluent_variables", &builder::fluent_variables>,
                           urd::field<"fluent_facts", &builder::fluent_facts>,
                           urd::field<"ground_actions", &builder::ground_actions>,
                           urd::field<"deterministic_ground_actions", &builder::deterministic_ground_actions>,
                           urd::field<"nondeterministic_ground_actions", &builder::nondeterministic_ground_actions>,
                           urd::field<"probabilistic_ground_actions", &builder::probabilistic_ground_actions>,
                           urd::field<"general_ground_actions", &builder::general_ground_actions>,
                           urd::field<"deterministic_ground_durative_actions", &builder::deterministic_ground_durative_actions>,
                           urd::field<"nondeterministic_ground_durative_actions", &builder::nondeterministic_ground_durative_actions>,
                           urd::field<"probabilistic_ground_durative_actions", &builder::probabilistic_ground_durative_actions>,
                           urd::field<"general_ground_durative_actions", &builder::general_ground_durative_actions>,
                           urd::field<"ground_axioms", &builder::ground_axioms>> {};
    }
};

}  // namespace urd

#endif
