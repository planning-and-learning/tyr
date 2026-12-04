// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/datalog/analysis/listeners.hpp"

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/analysis/stratification.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/expression_properties.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <cista/containers/vector.h>
#include <gtl/phmap.hpp>
#include <type_traits>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <urd/kinds.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::formalism::analysis
{
namespace
{
void add_stratum_listeners(const RuleStratum<LiftedTag>& stratum, const formalism::Repository& context, TypedListenerStratum& listeners)
{
    for (const auto rule : stratum)
    {
        const auto rule_view = urd::resolve(rule, context);

        for (const auto literal : rule_view.body().template literals<formalism::FluentTag>())
            if (literal.polarity())
                listeners.fluent_predicates[literal.atom().predicate().index()].insert(rule);

        for (const auto literal : rule_view.body().template literals<formalism::DerivedTag>())
            if (literal.polarity())
                listeners.derived_predicates[literal.atom().predicate().index()].insert(rule);

        auto reads = urd::Store<urd::set<formalism::FunctionTermView<LiftedTag, formalism::FluentTag>>> {};
        formalism::collect_reads(rule_view.body(), reads);
        for (const auto term : reads)
            listeners.functions[term.function().index()].insert(rule);
    }
}
}

ListenerStrata compute_listeners(const RuleStrata<LiftedTag>& strata, const formalism::Repository& context)
{
    auto listeners = ListenerStrata();

    for (const auto& stratum : strata.data)
    {
        auto listeners_in_stratum = ListenerStratum {};

        add_stratum_listeners(stratum, context, listeners_in_stratum);

        listeners.data.push_back(std::move(listeners_in_stratum));
    }

    // std::cout << listeners.data << std::endl;

    return listeners;
}
}
