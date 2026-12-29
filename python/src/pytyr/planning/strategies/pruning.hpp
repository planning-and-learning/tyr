// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_STRATEGIES_PRUNING_HPP_
#define TYR_PYTHON_PLANNING_STRATEGIES_PRUNING_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/trampoline.h>
#include <string>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/states/unextended_state_view.hpp>
#include <tyr/planning/strategies/pruning.hpp>
#include <urd/python/bindings.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
class PyPruningStrategy : public PruningStrategy<Kind>
{
public:
    using Base = PruningStrategy<Kind>;

    NB_TRAMPOLINE(Base);

    [[nodiscard]] PruningStrategyPtr<Kind> make_worker(urd::index<Worker> index) const override { NB_OVERRIDE_PURE(make_worker, index); }

    bool should_prune_state(const UnextendedStateBuilderView<Kind>& state) override { NB_OVERRIDE(should_prune_state, state); }

    bool should_prune_successor_state(const UnextendedStateBuilderView<Kind>& succ_state, const StateDelta& delta, bool parent_is_start, bool is_new) override
    { NB_OVERRIDE(should_prune_successor_state, succ_state, delta, parent_is_start, is_new); }
};

template<TaskKind Kind>
void bind_pruning_strategy(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = PruningStrategy<Kind>;

    nb::class_<T, PyPruningStrategy<Kind>>(m, name.c_str())  //
        .def(nb::init<>())
        .def("make_worker", &T::make_worker, "worker_index"_a)
        .def("should_prune_state",
             nb::overload_cast<const UnextendedStateBuilderView<Kind>&>(&T::should_prune_state),
             "state"_a,
             "A search calls it with views it owns, valid during the call: keep one by copying it (a registered state: state.pack(); a state: "
             "UnextendedStateBuilder.assign).")
        .def("should_prune_successor_state",
             nb::overload_cast<const UnextendedStateBuilderView<Kind>&, const StateDelta&, bool, bool>(&T::should_prune_successor_state),
             "A search calls it at the worker that owns succ_state, with views it owns, valid during the call: keep one by copying it (a "
             "registered state: state.pack(); a state: UnextendedStateBuilder.assign).",
             "succ_state"_a,
             "delta"_a,
             "parent_is_start"_a,
             "is_new"_a);
}

}  // namespace tyr::planning

#endif
