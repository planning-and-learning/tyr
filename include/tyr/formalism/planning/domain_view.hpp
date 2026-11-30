// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DOMAIN_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_DOMAIN_VIEW_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/domain_data.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <fmt/base.h>
#include <urd/elements/flat.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::Domain, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    decltype(auto) name() const noexcept { return self().template member<&urd::record_of<V>::name>(); }

    /// What it requires of a planner, as its parser set them from what it uses.
    decltype(auto) requirements() const noexcept { return self().template member<&urd::record_of<V>::requirements>(); }

    auto static_predicates() const noexcept { return self().template member<&urd::record_of<V>::static_predicates>(); }

    auto fluent_predicates() const noexcept { return self().template member<&urd::record_of<V>::fluent_predicates>(); }

    auto derived_predicates() const noexcept { return self().template member<&urd::record_of<V>::derived_predicates>(); }

    auto static_functions() const noexcept { return self().template member<&urd::record_of<V>::static_functions>(); }

    auto fluent_functions() const noexcept { return self().template member<&urd::record_of<V>::fluent_functions>(); }

    auto total_cost_function() const noexcept { return self().template member<&urd::record_of<V>::total_cost_function>(); }

    auto total_time_function() const noexcept { return self().template member<&urd::record_of<V>::total_time_function>(); }

    auto constants() const noexcept { return self().template member<&urd::record_of<V>::constants>(); }

    /// Its actions and durative actions of every environment, as their ActionVariants.
    auto actions() const noexcept { return self().template member<&urd::record_of<V>::actions>(); }

    auto deterministic_actions() const noexcept { return self().template member<&urd::record_of<V>::deterministic_actions>(); }

    auto nondeterministic_actions() const noexcept { return self().template member<&urd::record_of<V>::nondeterministic_actions>(); }

    auto probabilistic_actions() const noexcept { return self().template member<&urd::record_of<V>::probabilistic_actions>(); }

    auto general_actions() const noexcept { return self().template member<&urd::record_of<V>::general_actions>(); }

    auto deterministic_durative_actions() const noexcept { return self().template member<&urd::record_of<V>::deterministic_durative_actions>(); }

    auto nondeterministic_durative_actions() const noexcept { return self().template member<&urd::record_of<V>::nondeterministic_durative_actions>(); }

    auto probabilistic_durative_actions() const noexcept { return self().template member<&urd::record_of<V>::probabilistic_durative_actions>(); }

    auto general_durative_actions() const noexcept { return self().template member<&urd::record_of<V>::general_durative_actions>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    /// Its actions of environment E.
    template<::tyr::EnvironmentTag E>
    auto actions() const noexcept
    { return self().template member<::tyr::formalism::domain_actions_of<E>>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    /// Its durative actions of environment E.
    template<::tyr::EnvironmentTag E>
    auto durative_actions() const noexcept
    { return self().template member<::tyr::formalism::domain_durative_actions_of<E>>(); }

    auto axioms() const noexcept { return self().template member<&urd::record_of<V>::axioms>(); }

    /// Its formulas over the state trajectory (PDDL 3 domain constraints).
    auto constraints() const noexcept { return self().template member<&urd::record_of<V>::constraints>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind T>
    auto predicates() const noexcept
    { return self().template member<::tyr::formalism::domain_predicates_of<T>>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind T>
    auto functions() const noexcept
    { return self().template member<::tyr::formalism::domain_functions_of<T>>(); }
};
}  // namespace urd

/// A domain: (define (domain name) its requirements, constants, predicates and functions (one per line), axioms and actions (one per line)).
template<>
struct fmt::formatter<urd::index_view<tyr::formalism::Domain, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Domain, tyr::formalism::Repository>& value, fmt::format_context& context) const;
};

#endif
