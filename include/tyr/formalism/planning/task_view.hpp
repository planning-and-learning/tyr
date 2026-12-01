// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TASK_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_TASK_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_data.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <concepts>
#include <cstddef>
#include <fmt/base.h>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind Kind, typename V>
struct view_mixin<::tyr::formalism::Task<Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    decltype(auto) name() const noexcept { return self().template member<&urd::record_of<V>::name>(); }

    /// What it requires of a planner, as its parser set them from what it uses.
    decltype(auto) requirements() const noexcept { return self().template member<&urd::record_of<V>::requirements>(); }

    auto domain() const noexcept { return self().template member<&urd::record_of<V>::domain>(); }

    auto derived_predicates() const noexcept { return self().template member<&urd::record_of<V>::derived_predicates>(); }

    auto objects() const noexcept { return self().template member<&urd::record_of<V>::objects>(); }

    auto static_atoms() const noexcept { return self().template member<&urd::record_of<V>::static_atoms>(); }

    auto fluent_atoms() const noexcept { return self().template member<&urd::record_of<V>::fluent_atoms>(); }

    auto derived_atoms() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::derived_atoms>(); }

    auto static_fterm_values() const noexcept { return self().template member<&urd::record_of<V>::static_fterm_values>(); }

    auto fluent_fterm_values() const noexcept { return self().template member<&urd::record_of<V>::fluent_fterm_values>(); }

    auto total_cost_fterm_value() const noexcept { return self().template member<&urd::record_of<V>::total_cost_fterm_value>(); }

    auto goal() const noexcept { return self().template member<&urd::record_of<V>::goal>(); }

    auto metric() const noexcept { return self().template member<&urd::record_of<V>::metric>(); }

    auto axioms() const noexcept { return self().template member<&urd::record_of<V>::axioms>(); }

    /// Timed initial literals (PDDL 2.2), by time.
    auto timed_literals() const noexcept { return self().template member<&urd::record_of<V>::timed_literals>(); }

    /// Its formulas over the state trajectory beside its domain's: its constraints, its goal's modal parts and its goal
    /// preferences.
    auto constraints() const noexcept { return self().template member<&urd::record_of<V>::constraints>(); }

    /// Its named preferences, its domain's included: what (is-violated name) reads.
    auto preferences() const noexcept { return self().template member<&urd::record_of<V>::preferences>(); }

    /// The outcomes of its probabilistic initial effects (PPDDL), by effect.
    auto initial_outcomes() const noexcept { return self().template member<&urd::record_of<V>::initial_outcomes>(); }

    /// The reward of reaching its goal (PPDDL), where it has one.
    auto goal_reward() const noexcept { return self().template member<&urd::record_of<V>::goal_reward>(); }

    auto fluent_variables() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::fluent_variables>(); }

    auto fluent_facts() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::fluent_facts>(); }

    /// Its ground actions and ground durative actions of every environment, as their ActionVariants.
    auto ground_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::ground_actions>(); }

    auto deterministic_ground_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::deterministic_ground_actions>(); }

    auto nondeterministic_ground_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::nondeterministic_ground_actions>(); }

    auto probabilistic_ground_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::probabilistic_ground_actions>(); }

    auto general_ground_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::general_ground_actions>(); }

    auto deterministic_ground_durative_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::deterministic_ground_durative_actions>(); }

    auto nondeterministic_ground_durative_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::nondeterministic_ground_durative_actions>(); }

    auto probabilistic_ground_durative_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::probabilistic_ground_durative_actions>(); }

    auto general_ground_durative_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::general_ground_durative_actions>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    /// Its ground actions of environment E.
    template<::tyr::EnvironmentTag E>
    auto ground_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<::tyr::formalism::task_ground_actions_of<E>>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    /// Its ground durative actions of environment E.
    template<::tyr::EnvironmentTag E>
    auto ground_durative_actions() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<::tyr::formalism::task_ground_durative_actions_of<E>>(); }

    auto ground_axioms() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::ground_axioms>(); }

    /// Its formulas over the state trajectory ground: quantifiers expanded, state formulas ground atoms.
    auto ground_constraints() const noexcept
        requires std::same_as<Kind, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::ground_constraints>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind T>
    auto atoms() const noexcept
    { return self().template member<::tyr::formalism::task_atoms_of<T, Kind>>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind T>
    auto fterm_values() const noexcept
    { return self().template member<::tyr::formalism::task_fterm_values_of<T, Kind>>(); }

    [[nodiscard]] size_t num_objects() const noexcept { return domain().constants().size() + objects().size(); }

    /// Whether it has axioms: a lifted task its own or its domain's, a ground task its ground axioms.
    bool has_axioms() const noexcept
    {
        if constexpr (std::same_as<Kind, ::tyr::GroundTag>)
            return !ground_axioms().empty();
        else
            return !axioms().empty() || !domain().axioms().empty();
    }

    /// The direction its metric is optimized in: its metric's (minimize where it has none).
    ::tyr::formalism::OptimizationDirection direction() const
    {
        const auto metric_or_none = metric();
        return metric_or_none.has_value() ? metric_or_none->optimization_direction() : ::tyr::formalism::OptimizationDirection::Minimize;
    }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"num_objects", &view_mixin::num_objects>,
                              urd::function<"has_axioms", &view_mixin::has_axioms>,
                              urd::function<"direction", &view_mixin::direction>> {};
    }
};
}  // namespace urd

/// A task as a PDDL problem: (define (problem name) its domain, objects, initial state, goal and metric, one per line); a ground task is written as the problem
/// it grounds.
template<tyr::TaskKind T>
struct fmt::formatter<urd::index_view<tyr::formalism::Task<T>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Task<T>, tyr::formalism::Repository>& value, fmt::format_context& context) const;
};

#endif
