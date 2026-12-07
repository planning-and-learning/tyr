// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TASK_DATA_HPP_
#define TYR_FORMALISM_PLANNING_TASK_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

template<>
struct data<::tyr::formalism::Task<::tyr::LiftedTag>>
{
    urd::key<::tyr::formalism::Task<::tyr::LiftedTag>> index;
    urd::flat_string name;
    urd::Store<urd::sequence<::tyr::formalism::RequirementKind>, urd::flat> requirements;
    urd::index<::tyr::formalism::Domain> domain;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>>, urd::flat> derived_predicates;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> objects;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_atoms;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_atoms;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_fterm_values;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_fterm_values;
    urd::flat_optional<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>>> total_cost_fterm_value;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> goal;
    urd::flat_optional<urd::index<::tyr::formalism::Metric>> metric;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>>, urd::flat> axioms;
    /// Timed initial literals (PDDL 2.2), by time.
    urd::Store<urd::sequence<urd::index<::tyr::formalism::TimedLiteral>>, urd::flat> timed_literals;
    /// The outcomes of its probabilistic initial effects (PPDDL), by effect; none where its initial state is certain.
    urd::Store<urd::sequence<urd::index<::tyr::formalism::InitialOutcome>>, urd::flat> initial_outcomes;
    /// The reward of reaching its goal (PPDDL's :goal-reward), where it has one.
    urd::flat_optional<ygg::float_t> goal_reward;

    data() = default;

    data(urd::flat_string name_,
         urd::Store<urd::sequence<::tyr::formalism::RequirementKind>, urd::flat> requirements_,
         urd::index<::tyr::formalism::Domain> domain_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>>, urd::flat> derived_predicates_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> objects_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_atoms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_atoms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat>
             static_fterm_values_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat>
             fluent_fterm_values_,
         urd::flat_optional<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>>> total_cost_fterm_value_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> goal_,
         urd::flat_optional<urd::index<::tyr::formalism::Metric>> metric_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>>, urd::flat> axioms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::TimedLiteral>>, urd::flat> timed_literals_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::InitialOutcome>>, urd::flat> initial_outcomes_,
         urd::flat_optional<ygg::float_t> goal_reward_) :
        index(),
        name(std::move(name_)),
        requirements(std::move(requirements_)),
        domain(domain_),
        derived_predicates(std::move(derived_predicates_)),
        objects(std::move(objects_)),
        static_atoms(std::move(static_atoms_)),
        fluent_atoms(std::move(fluent_atoms_)),
        static_fterm_values(std::move(static_fterm_values_)),
        fluent_fterm_values(std::move(fluent_fterm_values_)),
        total_cost_fterm_value(std::move(total_cost_fterm_value_)),
        goal(goal_),
        metric(std::move(metric_)),
        axioms(std::move(axioms_)),
        timed_literals(std::move(timed_literals_)),
        initial_outcomes(std::move(initial_outcomes_)),
        goal_reward(std::move(goal_reward_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &data::name>,
                           urd::field<"requirements", &data::requirements, urd::sorted, urd::unique>,
                           urd::field<"domain", &data::domain>,
                           urd::field<"derived_predicates", &data::derived_predicates, urd::sorted, urd::unique>,
                           urd::field<"objects", &data::objects, urd::sorted, urd::unique>,
                           urd::field<"static_atoms", &data::static_atoms, urd::sorted, urd::unique>,
                           urd::field<"fluent_atoms", &data::fluent_atoms, urd::sorted, urd::unique>,
                           urd::field<"static_fterm_values", &data::static_fterm_values, urd::sorted, urd::unique>,
                           urd::field<"fluent_fterm_values", &data::fluent_fterm_values, urd::sorted, urd::unique>,
                           urd::field<"total_cost_fterm_value", &data::total_cost_fterm_value>,
                           urd::field<"goal", &data::goal>,
                           urd::field<"metric", &data::metric>,
                           urd::field<"axioms", &data::axioms, urd::sorted, urd::unique>,
                           urd::field<"timed_literals", &data::timed_literals>,
                           urd::field<"initial_outcomes", &data::initial_outcomes>,
                           urd::field<"goal_reward", &data::goal_reward>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Task<::tyr::LiftedTag>> key() const noexcept { return urd::key<::tyr::formalism::Task<::tyr::LiftedTag>>(index); }
};

template<>
struct data<::tyr::formalism::Task<::tyr::GroundTag>>
{
    urd::key<::tyr::formalism::Task<::tyr::GroundTag>> index;
    urd::flat_string name;
    urd::Store<urd::sequence<::tyr::formalism::RequirementKind>, urd::flat> requirements;
    urd::index<::tyr::formalism::Domain> domain;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>>, urd::flat> derived_predicates;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> objects;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_atoms;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_atoms;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>>>, urd::flat> derived_atoms;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_fterm_values;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_fterm_values;
    urd::flat_optional<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>>> total_cost_fterm_value;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> goal;
    urd::flat_optional<urd::index<::tyr::formalism::Metric>> metric;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>>, urd::flat> axioms;
    /// Timed initial literals (PDDL 2.2), by time.
    urd::Store<urd::sequence<urd::index<::tyr::formalism::TimedLiteral>>, urd::flat> timed_literals;
    /// The outcomes of its probabilistic initial effects (PPDDL), by effect; none where its initial state is certain.
    urd::Store<urd::sequence<urd::index<::tyr::formalism::InitialOutcome>>, urd::flat> initial_outcomes;
    /// The reward of reaching its goal (PPDDL's :goal-reward), where it has one.
    urd::flat_optional<ygg::float_t> goal_reward;

    /// FDR-related
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>>>, urd::flat> fluent_variables;
    urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> fluent_facts;
    /// Its ground actions and ground durative actions of every environment, as their ActionVariants.
    urd::Store<urd::sequence<urd::index<::tyr::formalism::ActionVariant<::tyr::GroundTag>>>, urd::flat> ground_actions;
    /// Its ground actions, one list per environment.
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>>>, urd::flat> deterministic_ground_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::NondeterministicTag>>>, urd::flat> nondeterministic_ground_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::ProbabilisticTag>>>, urd::flat> probabilistic_ground_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::GeneralTag>>>, urd::flat> general_ground_actions;
    /// Its ground durative actions, one list per environment.
    urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::DeterministicTag>>>, urd::flat>
        deterministic_ground_durative_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::NondeterministicTag>>>, urd::flat>
        nondeterministic_ground_durative_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::ProbabilisticTag>>>, urd::flat>
        probabilistic_ground_durative_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::GeneralTag>>>, urd::flat> general_ground_durative_actions;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Axiom<::tyr::GroundTag>>>, urd::flat> ground_axioms;

    data() = default;

    data(urd::flat_string name_,
         urd::Store<urd::sequence<::tyr::formalism::RequirementKind>, urd::flat> requirements_,
         urd::index<::tyr::formalism::Domain> domain_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>>>, urd::flat> derived_predicates_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Object>>, urd::flat> objects_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat> static_atoms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_atoms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>>>, urd::flat> derived_atoms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::StaticTag>>>, urd::flat>
             static_fterm_values_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat>
             fluent_fterm_values_,
         urd::flat_optional<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>>> total_cost_fterm_value_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> goal_,
         urd::flat_optional<urd::index<::tyr::formalism::Metric>> metric_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Axiom<::tyr::LiftedTag>>>, urd::flat> axioms_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::TimedLiteral>>, urd::flat> timed_literals_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::InitialOutcome>>, urd::flat> initial_outcomes_,
         urd::flat_optional<ygg::float_t> goal_reward_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>>>, urd::flat> fluent_variables_,
         urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> fluent_facts_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::ActionVariant<::tyr::GroundTag>>>, urd::flat> ground_action_variants_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::DeterministicTag>>>, urd::flat> deterministic_ground_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::NondeterministicTag>>>, urd::flat>
             nondeterministic_ground_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::ProbabilisticTag>>>, urd::flat> probabilistic_ground_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Action<::tyr::GroundTag, ::tyr::GeneralTag>>>, urd::flat> general_ground_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::DeterministicTag>>>, urd::flat>
             deterministic_ground_durative_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::NondeterministicTag>>>, urd::flat>
             nondeterministic_ground_durative_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::ProbabilisticTag>>>, urd::flat>
             probabilistic_ground_durative_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::DurativeAction<::tyr::GroundTag, ::tyr::GeneralTag>>>, urd::flat>
             general_ground_durative_actions_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Axiom<::tyr::GroundTag>>>, urd::flat> ground_axioms_) :
        index(),
        name(std::move(name_)),
        requirements(std::move(requirements_)),
        domain(domain_),
        derived_predicates(std::move(derived_predicates_)),
        objects(std::move(objects_)),
        static_atoms(std::move(static_atoms_)),
        fluent_atoms(std::move(fluent_atoms_)),
        derived_atoms(std::move(derived_atoms_)),
        static_fterm_values(std::move(static_fterm_values_)),
        fluent_fterm_values(std::move(fluent_fterm_values_)),
        total_cost_fterm_value(std::move(total_cost_fterm_value_)),
        goal(goal_),
        metric(std::move(metric_)),
        axioms(std::move(axioms_)),
        timed_literals(std::move(timed_literals_)),
        initial_outcomes(std::move(initial_outcomes_)),
        goal_reward(std::move(goal_reward_)),
        fluent_variables(std::move(fluent_variables_)),
        fluent_facts(std::move(fluent_facts_)),
        ground_actions(std::move(ground_action_variants_)),
        deterministic_ground_actions(std::move(deterministic_ground_actions_)),
        nondeterministic_ground_actions(std::move(nondeterministic_ground_actions_)),
        probabilistic_ground_actions(std::move(probabilistic_ground_actions_)),
        general_ground_actions(std::move(general_ground_actions_)),
        deterministic_ground_durative_actions(std::move(deterministic_ground_durative_actions_)),
        nondeterministic_ground_durative_actions(std::move(nondeterministic_ground_durative_actions_)),
        probabilistic_ground_durative_actions(std::move(probabilistic_ground_durative_actions_)),
        general_ground_durative_actions(std::move(general_ground_durative_actions_)),
        ground_axioms(std::move(ground_axioms_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"name", &data::name>,
                           urd::field<"requirements", &data::requirements, urd::sorted, urd::unique>,
                           urd::field<"domain", &data::domain>,
                           urd::field<"derived_predicates", &data::derived_predicates, urd::sorted, urd::unique>,
                           urd::field<"objects", &data::objects, urd::sorted, urd::unique>,
                           urd::field<"static_atoms", &data::static_atoms, urd::sorted, urd::unique>,
                           urd::field<"fluent_atoms", &data::fluent_atoms, urd::sorted, urd::unique>,
                           urd::field<"derived_atoms", &data::derived_atoms, urd::sorted, urd::unique>,
                           urd::field<"static_fterm_values", &data::static_fterm_values, urd::sorted, urd::unique>,
                           urd::field<"fluent_fterm_values", &data::fluent_fterm_values, urd::sorted, urd::unique>,
                           urd::field<"total_cost_fterm_value", &data::total_cost_fterm_value>,
                           urd::field<"goal", &data::goal>,
                           urd::field<"metric", &data::metric>,
                           urd::field<"axioms", &data::axioms, urd::sorted, urd::unique>,
                           urd::field<"timed_literals", &data::timed_literals>,
                           urd::field<"initial_outcomes", &data::initial_outcomes>,
                           urd::field<"goal_reward", &data::goal_reward>,
                           urd::field<"fluent_variables", &data::fluent_variables, urd::sorted, urd::unique>,
                           urd::field<"fluent_facts", &data::fluent_facts, urd::sorted, urd::unique>,
                           urd::field<"ground_actions", &data::ground_actions>,
                           urd::field<"deterministic_ground_actions", &data::deterministic_ground_actions, urd::sorted, urd::unique>,
                           urd::field<"nondeterministic_ground_actions", &data::nondeterministic_ground_actions, urd::sorted, urd::unique>,
                           urd::field<"probabilistic_ground_actions", &data::probabilistic_ground_actions, urd::sorted, urd::unique>,
                           urd::field<"general_ground_actions", &data::general_ground_actions, urd::sorted, urd::unique>,
                           urd::field<"deterministic_ground_durative_actions", &data::deterministic_ground_durative_actions, urd::sorted, urd::unique>,
                           urd::field<"nondeterministic_ground_durative_actions", &data::nondeterministic_ground_durative_actions, urd::sorted, urd::unique>,
                           urd::field<"probabilistic_ground_durative_actions", &data::probabilistic_ground_durative_actions, urd::sorted, urd::unique>,
                           urd::field<"general_ground_durative_actions", &data::general_ground_durative_actions, urd::sorted, urd::unique>,
                           urd::field<"ground_axioms", &data::ground_axioms, urd::sorted, urd::unique>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Task<::tyr::GroundTag>> key() const noexcept { return urd::key<::tyr::formalism::Task<::tyr::GroundTag>>(index); }
};

}

namespace tyr::formalism
{
/// The member holding the F-atoms of a task: a ground task also holds derived atoms.
template<urd::HasFields R, FactKind F, TaskKind T>
inline constexpr auto task_atoms_of = tagged_member_pointer<StaticFluentTags, F, &R::static_atoms, &R::fluent_atoms>;
template<urd::HasFields R, FactKind F>
inline constexpr auto task_atoms_of<R, F, GroundTag> = tagged_member_pointer<StaticFluentDerivedTags, F, &R::static_atoms, &R::fluent_atoms, &R::derived_atoms>;

/// The member holding the F-function term values of a task.
template<urd::HasFields R, FactKind F>
inline constexpr auto task_fterm_values_of = tagged_member_pointer<StaticFluentTags, F, &R::static_fterm_values, &R::fluent_fterm_values>;
/// The member holding a ground task's ground actions of environment E, and its ground durative actions of E.
template<urd::HasFields R, EnvironmentTag E>
inline constexpr auto task_ground_actions_of = tagged_member_pointer<EnvironmentTags,
                                                                     E,
                                                                     &R::deterministic_ground_actions,
                                                                     &R::nondeterministic_ground_actions,
                                                                     &R::probabilistic_ground_actions,
                                                                     &R::general_ground_actions>;

template<urd::HasFields R, EnvironmentTag E>
inline constexpr auto task_ground_durative_actions_of = tagged_member_pointer<EnvironmentTags,
                                                                              E,
                                                                              &R::deterministic_ground_durative_actions,
                                                                              &R::nondeterministic_ground_durative_actions,
                                                                              &R::probabilistic_ground_durative_actions,
                                                                              &R::general_ground_durative_actions>;
}

#endif
