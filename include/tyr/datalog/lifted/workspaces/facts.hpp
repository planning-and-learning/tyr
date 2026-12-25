// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_WORKSPACES_FACTS_HPP_
#define TYR_DATALOG_LIFTED_WORKSPACES_FACTS_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/fact_sets.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <yggdrasil/core/closed_interval.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{
template<>
struct FactsWorkspace<LiftedTag>
{
    MutableFactSets fact_sets;
    MutableFactSets delta_fact_sets;  ///< Facts committed since the rules last ran.

    /// The program's facts of each mutable kind.
    FactsWorkspace(formalism::ProgramView<LiftedTag> program, const formalism::Repository& workspace_repository);

    template<formalism::FactKind F>
    bool insert(formalism::PredicateRowKey<F> binding)
    {
        if (!tyr::datalog::insert(fact_sets, binding))
            return false;
        tyr::datalog::insert(delta_fact_sets, binding);
        return true;
    }

    bool insert(formalism::FunctionRowKey<formalism::FluentTag> binding, const ygg::ClosedInterval<ygg::float_t>& interval)
    { return tyr::datalog::insert(fact_sets.get(formalism::FluentTag {}), binding, interval); }

    void reset();

    const formalism::Repository* repository;  ///< The workspace repository the bindings live in (or below).
};

template<>
struct ConstFactsWorkspace<LiftedTag>
{
    TaggedFactSets<formalism::StaticTag> fact_sets;

    explicit ConstFactsWorkspace(formalism::PredicateListView<formalism::StaticTag> predicates,
                                 formalism::FunctionListView<formalism::StaticTag> functions,
                                 formalism::AtomListView<GroundTag, formalism::StaticTag> atoms,
                                 formalism::FunctionTermValueListView<GroundTag, formalism::StaticTag> fterm_values,
                                 const formalism::Repository& program_repository);
};

}

#endif
