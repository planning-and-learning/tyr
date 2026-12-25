// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DOMAIN_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_DOMAIN_VIEW_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/domain_data.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <fmt/base.h>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::Domain, V>
{
    decltype(auto) name() const noexcept { return member<&record_of<V>::name>(*this); }

    /// What it requires of a planner, as its parser set them from what it uses.
    decltype(auto) requirements() const noexcept { return member<&record_of<V>::requirements>(*this); }

    auto static_predicates() const noexcept { return member<&record_of<V>::static_predicates>(*this); }

    auto fluent_predicates() const noexcept { return member<&record_of<V>::fluent_predicates>(*this); }

    auto derived_predicates() const noexcept { return member<&record_of<V>::derived_predicates>(*this); }

    auto static_functions() const noexcept { return member<&record_of<V>::static_functions>(*this); }

    auto fluent_functions() const noexcept { return member<&record_of<V>::fluent_functions>(*this); }

    auto total_cost_function() const noexcept { return member<&record_of<V>::total_cost_function>(*this); }

    auto total_time_function() const noexcept { return member<&record_of<V>::total_time_function>(*this); }

    auto constants() const noexcept { return member<&record_of<V>::constants>(*this); }

    /// Its actions and durative actions of every environment, as their ActionVariants.
    auto actions() const noexcept { return member<&record_of<V>::actions>(*this); }

    auto axioms() const noexcept { return member<&record_of<V>::axioms>(*this); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind T>
    auto predicates(T /*kind*/) const noexcept
    { return member<::tyr::formalism::domain_predicates_of<record_of<V>, T>>(*this); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind T>
    auto functions(T /*kind*/) const noexcept
    { return member<::tyr::formalism::domain_functions_of<record_of<V>, T>>(*this); }
};
}  // namespace urd

/// A domain: (define (domain name) its requirements, constants, predicates and functions (one per line), axioms and actions (one per line)).
template<>
struct fmt::formatter<urd::index_view<tyr::formalism::Domain, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Domain, tyr::formalism::Repository>& value, fmt::format_context& context) const;
};

#endif
