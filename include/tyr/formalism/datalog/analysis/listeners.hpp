// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_ANALYSIS_LISTENERS_HPP_
#define TYR_FORMALISM_DATALOG_ANALYSIS_LISTENERS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/analysis/declarations.hpp"
#include "tyr/formalism/datalog/analysis/stratification.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <concepts>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <vector>
#include <yggdrasil/core/family.hpp>

namespace tyr::formalism::analysis
{

using RuleIndexSet = urd::Store<urd::set<urd::index<formalism::Rule<LiftedTag>>>>;

/// The rules of a stratum that read the predicates of kind F, by predicate.
template<formalism::FactKind F>
using PredicateListeners = urd::Store<urd::map<urd::index<formalism::Predicate<F>>, RuleIndexSet>>;

/// The rules of a stratum that read each fluent and derived predicate (a positive literal) and each fluent function.
struct TypedListenerStratum
{
    PredicateListeners<formalism::FluentTag> fluent_predicates;
    PredicateListeners<formalism::DerivedTag> derived_predicates;
    urd::Store<urd::map<urd::index<formalism::Function<formalism::FluentTag>>, RuleIndexSet>> functions;

    /// The listeners of the predicates of kind F, fluent or derived.
    template<formalism::FactKind F>
    [[nodiscard]] const PredicateListeners<F>& predicates() const noexcept
    {
        if constexpr (std::same_as<F, formalism::FluentTag>)
            return fluent_predicates;
        else
            return derived_predicates;
    }

    template<formalism::FactKind F>
    PredicateListeners<F>& predicates() noexcept
    {
        if constexpr (std::same_as<F, formalism::FluentTag>)
            return fluent_predicates;
        else
            return derived_predicates;
    }
};

using ListenerStratum = TypedListenerStratum;

struct ListenerStrata
{
    urd::Store<urd::sequence<ListenerStratum>> data;
};

ListenerStrata compute_listeners(const RuleStrata<LiftedTag>& strata, const formalism::Repository& context);
}

#endif
