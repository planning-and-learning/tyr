// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_OPTIONS_HPP_
#define TYR_PYTHON_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_OPTIONS_HPP_

#include "pytyr/planning/planning.hpp"

namespace tyr::planning
{

/// The constructor and the options the searches share (SearchOptions).
template<TaskKind Kind, typename T>
void bind_search_options(nb::class_<T>& options)
{
    options.def(nb::init<>())
        .def_prop_rw(
            "start_node",
            [](const T& self) { return self.start_node; },
            [](T& self, const std::optional<NodeForm<Kind>>& node)
            {
                // A node of any form, kept by its state's key (keyed_node) through its repository.
                if (node.has_value())
                    self.start_node.emplace(keyed_node<Kind>(*node), &node->context());
                else
                    self.start_node.reset();
            },
            nb::for_setter(nb::keep_alive<1, 2>()))
        .def_rw("event_handler", &T::event_handler)
        .def_rw("pruning_strategy", &T::pruning_strategy)
        .def_rw("goal_strategy", &T::goal_strategy)
        .def_rw("search_budget", &T::search_budget)
        .def_rw("num_shared_search_workers", &T::num_shared_search_workers)
        .def_rw("num_distributed_search_workers", &T::num_distributed_search_workers)
        .def_rw("state_ownership", &T::state_ownership)
        .def_rw("dist_hash_mode", &T::dist_hash_mode)
        .def_rw("random_seed", &T::random_seed)
        .def_rw("shuffle_successors", &T::shuffle_successors);
}

}  // namespace tyr::planning

#endif
