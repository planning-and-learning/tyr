// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_FIRED_EFFECTS_HPP_
#define TYR_PLANNING_SUCCESSORS_FIRED_EFFECTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"

#include <algorithm>
#include <span>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{
/// A numeric effect that fired: its function term, its operation, and its operand read in the parent state.
struct FiredNumericEffect
{
    urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm;
    formalism::NumericEffectOperatorKind operation {};
    ygg::float_t operand {};
};

/// A total-cost effect that fired: its operation and its operand read in the parent state.
struct FiredCostEffect
{
    formalism::NumericEffectOperatorKind operation {};
    ygg::float_t operand {};
};

/// What a happening does, as data: the facts its firing effects delete and add, its numeric effects in the order they
/// fired (several on one term combine, each on the successor's value so far), and its total-cost effects. What it writes
/// is its facts' variables and its numeric effects' terms, changed or not (as PDDL 2.1's mutex rule counts them).
/// Pooled: clear() keeps the buffers.
class FiredEffects
{
public:
    void clear() noexcept
    {
        m_deletes.clear();
        m_adds.clear();
        m_numerics.clear();
        m_costs.clear();
    }

    void add_delete(urd::data<formalism::FDRFact<formalism::FluentTag>> fact) { m_deletes.push_back(fact); }

    void add_add(urd::data<formalism::FDRFact<formalism::FluentTag>> fact) { m_adds.push_back(fact); }

    void add_numeric(FiredNumericEffect effect) { m_numerics.push_back(effect); }

    void add_cost(FiredCostEffect effect) { m_costs.push_back(effect); }

    [[nodiscard]] const urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>, urd::flat>& deletes() const noexcept
    { return m_deletes; }

    [[nodiscard]] const urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>, urd::flat>& adds() const noexcept { return m_adds; }

    [[nodiscard]] std::span<const FiredNumericEffect> numerics() const noexcept { return std::span<const FiredNumericEffect>(m_numerics); }

    [[nodiscard]] std::span<const FiredCostEffect> costs() const noexcept { return std::span<const FiredCostEffect>(m_costs); }

    /// Whether it writes `variable` (deletes or adds a fact of it).
    [[nodiscard]] bool writes(urd::index<formalism::FDRVariable<formalism::FluentTag>> variable) const noexcept
    {
        const auto of = [&](const auto& fact) { return fact.variable == variable; };
        return std::ranges::any_of(m_deletes, of) || std::ranges::any_of(m_adds, of);
    }

    /// Whether it writes `term` (a numeric effect on it).
    [[nodiscard]] bool writes(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> term) const noexcept
    {
        return std::ranges::any_of(m_numerics, [&](const FiredNumericEffect& effect) { return effect.fterm == term; });
    }

    /// Whether it writes any variable.
    [[nodiscard]] bool writes_any_variable() const noexcept { return !m_deletes.empty() || !m_adds.empty(); }

private:
    urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>, urd::flat> m_deletes;
    urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>, urd::flat> m_adds;
    urd::Store<urd::sequence<FiredNumericEffect>> m_numerics;
    urd::Store<urd::sequence<FiredCostEffect>> m_costs;
};
}  // namespace tyr::planning

#endif
