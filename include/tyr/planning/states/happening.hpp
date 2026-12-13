// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_HAPPENING_HPP_
#define TYR_PLANNING_STATES_HAPPENING_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"
#include "tyr/planning/successors/fired_effects.hpp"

#include <algorithm>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/sorted_block_set.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{
/// What a happening reads: sets of FDR variables and fluent function terms, or every variable (a derived condition:
/// derived atoms follow from any fluent). Pooled: clear() keeps the buffers.
struct Reads
{
    urd::Store<urd::set<urd::index<formalism::FDRVariable<formalism::FluentTag>>>, urd::sorted, urd::retains> variables;
    urd::Store<urd::set<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>>, urd::sorted, urd::retains> terms;
    bool every_variable = false;

    void clear() noexcept
    {
        variables.clear();
        terms.clear();
        every_variable = false;
    }

    [[nodiscard]] bool reads(urd::index<formalism::FDRVariable<formalism::FluentTag>> variable) const noexcept
    { return every_variable || variables.contains(variable); }

    [[nodiscard]] bool reads(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> term) const noexcept
    { return terms.contains(term); }
};

/// A happening, as the frontier orders and records it: what it reads, what it reads over all (a start's: protected until
/// its action ends), and what it does (its writes). Pooled: clear() keeps the buffers.
struct Happening
{
    Reads reads;
    Reads over_all;
    FiredEffects effects;

    void clear() noexcept
    {
        reads.clear();
        over_all.clear();
        effects.clear();
    }
};
}  // namespace tyr::planning

#endif
