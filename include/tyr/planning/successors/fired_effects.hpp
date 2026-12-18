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
#include <urd/repr/values/sorted_block_set.hpp>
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
/// is its facts' variables and its numeric effects' terms, changed or not (as PDDL 2.1's mutex rule counts them), kept as
/// sets beside them. Pooled: clear() keeps the buffers.
class FiredEffects
{
public:
    void clear() noexcept
    {
        m_deletes.clear();
        m_adds.clear();
        m_numerics.clear();
        m_costs.clear();
        m_written_variables.clear();
        m_written_terms.clear();
    }

    void add_delete(urd::data<formalism::FDRFact<formalism::FluentTag>> fact)
    {
        m_deletes.push_back(fact);
        m_written_variables.insert(fact.variable);
    }

    void add_add(urd::data<formalism::FDRFact<formalism::FluentTag>> fact)
    {
        m_adds.push_back(fact);
        m_written_variables.insert(fact.variable);
    }

    void add_numeric(FiredNumericEffect effect)
    {
        m_numerics.push_back(effect);
        m_written_terms.insert(effect.fterm);
    }

    void add_cost(FiredCostEffect effect) { m_costs.push_back(effect); }

    [[nodiscard]] const urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>, urd::flat>& deletes() const noexcept
    { return m_deletes; }

    [[nodiscard]] const urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>, urd::flat>& adds() const noexcept { return m_adds; }

    [[nodiscard]] std::span<const FiredNumericEffect> numerics() const noexcept { return std::span<const FiredNumericEffect>(m_numerics); }

    [[nodiscard]] std::span<const FiredCostEffect> costs() const noexcept { return std::span<const FiredCostEffect>(m_costs); }

    /// The FDR variables it writes (deletes or adds a fact of), as a set.
    [[nodiscard]] const urd::Store<urd::set<urd::index<formalism::FDRVariable<formalism::FluentTag>>>, urd::sorted, urd::retains>&
    written_variables() const noexcept
    { return m_written_variables; }

    /// The fluent function terms it writes (a numeric effect on), as a set.
    [[nodiscard]] const urd::Store<urd::set<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>>, urd::sorted, urd::retains>&
    written_terms() const noexcept
    { return m_written_terms; }

    /// Whether it writes `variable` (deletes or adds a fact of it).
    [[nodiscard]] bool writes(urd::index<formalism::FDRVariable<formalism::FluentTag>> variable) const noexcept
    { return m_written_variables.contains(variable); }

    /// Whether it writes `term` (a numeric effect on it).
    [[nodiscard]] bool writes(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> term) const noexcept
    { return m_written_terms.contains(term); }

    /// Whether it writes any variable.
    [[nodiscard]] bool writes_any_variable() const noexcept { return !m_written_variables.empty(); }

private:
    urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>, urd::flat> m_deletes;
    urd::Store<urd::sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>, urd::flat> m_adds;
    urd::Store<urd::sequence<FiredNumericEffect>> m_numerics;
    urd::Store<urd::sequence<FiredCostEffect>> m_costs;
    urd::Store<urd::set<urd::index<formalism::FDRVariable<formalism::FluentTag>>>, urd::sorted, urd::retains> m_written_variables;
    urd::Store<urd::set<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>>, urd::sorted, urd::retains> m_written_terms;
};
}  // namespace tyr::planning

#endif
