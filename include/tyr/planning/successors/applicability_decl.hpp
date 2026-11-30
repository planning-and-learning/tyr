// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_APPLICABILITY_DECL_HPP_
#define TYR_PLANNING_SUCCESSORS_APPLICABILITY_DECL_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/atom_storage_view.hpp"
#include "tyr/planning/states/storages/fact_storage_view.hpp"
#include "tyr/planning/states/storages/monitor_storage_view.hpp"
#include "tyr/planning/states/storages/numeric_storage_view.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"
#include "tyr/planning/states/storages/temporal_storage_view.hpp"

#include <algorithm>
#include <cmath>
#include <urd/elements/builder.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

class SymbolicScope;

/// What applicability reads of a state: its task, its storages (its fluent facts, derived atoms, numeric values and agenda, each
/// a view through its state repository), the accumulators of the plan reaching it (what a metric reads), and the
/// symbolic scope evaluation reads and writes values and constraints over durations through (none outside a transition
/// of a task whose expressions read ?duration: then every value is a number). The state must outlive the context.
template<TaskKind Kind>
class StateContext
{
public:
    /// From the view of a state's builder (registered or being built): its storages, through its getters.
    template<urd::BuilderView V>
    StateContext(const Task<Kind>& task, const V& state, Accumulators accumulators = {}) :
        StateContext(task, state.fact_storage(), state.atom_storage(), state.numeric_storage(), state.temporal_storage(), state.monitor_storage(), accumulators)
    {
    }

    /// From a state being built (its builder), read through its state repository.
    StateContext(const StateRepository<Kind>& repository, const urd::builder<State<Kind>, StateRepository<Kind>>& state, Accumulators accumulators = {}) :
        StateContext(*repository.task(), StateBuilderView<Kind>(&state, &repository), accumulators)
    {
    }

    [[nodiscard]] const Task<Kind>& task() const noexcept { return *m_task; }

    [[nodiscard]] const FactStorageBuilderView<Kind>& fact_storage() const noexcept { return m_fact_storage; }

    [[nodiscard]] const AtomStorageBuilderView<Kind>& atom_storage() const noexcept { return m_atom_storage; }

    [[nodiscard]] const NumericStorageBuilderView<Kind>& numeric_storage() const noexcept { return m_numeric_storage; }

    /// Its running durative actions' ends.
    [[nodiscard]] const TemporalStorageBuilderView<Kind>& temporal_storage() const noexcept { return m_temporal_storage; }

    /// Its monitors (PDDL 3).
    [[nodiscard]] const MonitorStorageBuilderView<Kind>& monitor_storage() const noexcept { return m_monitor_storage; }

    [[nodiscard]] const Accumulators& accumulators() const noexcept { return m_accumulators; }

    [[nodiscard]] Accumulators& accumulators() noexcept { return m_accumulators; }

    /// Whether the fluent function term `fterm` has a value: a number its numeric storage holds, or one that depends on
    /// a duration not fixed yet (its temporal part's values: the numeric storage then has no number for it).
    [[nodiscard]] bool has_value(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>> fterm) const
    {
        if (!std::isnan(m_numeric_storage.get(fterm)))
            return true;
        const auto& values = m_temporal_storage.parts().values;
        return std::ranges::any_of(values, [&](const SymbolicValue& value) { return value.fterm == fterm.value; });
    }

    /// The scope symbolic evaluation goes through (none: every value is a number).
    [[nodiscard]] SymbolicScope* symbolic() const noexcept { return m_symbolic; }

    void set_symbolic(SymbolicScope* scope) noexcept { m_symbolic = scope; }

private:
    StateContext(const Task<Kind>& task,
                 FactStorageBuilderView<Kind> fact_storage,
                 AtomStorageBuilderView<Kind> atom_storage,
                 NumericStorageBuilderView<Kind> numeric_storage,
                 TemporalStorageBuilderView<Kind> temporal_storage,
                 MonitorStorageBuilderView<Kind> monitor_storage,
                 Accumulators accumulators) :
        m_task(&task),
        m_fact_storage(fact_storage),
        m_atom_storage(atom_storage),
        m_numeric_storage(numeric_storage),
        m_temporal_storage(temporal_storage),
        m_monitor_storage(monitor_storage),
        m_accumulators(accumulators),
        m_symbolic(nullptr)
    {
    }

    const Task<Kind>* m_task;
    FactStorageBuilderView<Kind> m_fact_storage;
    AtomStorageBuilderView<Kind> m_atom_storage;
    NumericStorageBuilderView<Kind> m_numeric_storage;
    TemporalStorageBuilderView<Kind> m_temporal_storage;
    MonitorStorageBuilderView<Kind> m_monitor_storage;
    Accumulators m_accumulators;
    SymbolicScope* m_symbolic;
};

}

#endif
