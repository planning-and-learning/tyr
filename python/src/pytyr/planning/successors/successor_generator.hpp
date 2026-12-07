// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_HPP_
#define TYR_PYTHON_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_HPP_

#include "pytyr/planning/module.hpp"

#include <cstdint>
#include <fmt/format.h>
#include <nanobind/nanobind.h>
#include <nanobind/stl/chrono.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <string>
#include <type_traits>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/environments/deterministic/successors/successor_builder.hpp>
#include <tyr/planning/environments/successors/successors.hpp>
#include <tyr/planning/nodes/node_view.hpp>
#include <tyr/planning/successors/successor_generator.hpp>
#include <tyr/planning/successors/transition_view.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::planning
{

/// check_action_binding of `binding` alone: the applicable actions of its schema evaluated in `node`'s state for it.
template<TaskKind Kind, formalism::ActionRowViewConcept Binding>
ActionBindingStatus check_alone(SuccessorGenerator<Kind>& generator, const NodeBuilderView<Kind>& node, Binding binding)
{
    const auto actions = generator.applicable_actions(node, ActionBindingFilter<Kind> { .action = action_of(binding), .accept = {}, .stop = {} });
    return generator.check_action_binding(actions, binding);
}

/// The successor generator and a transition's label, alike in every environment. A lifted binding (a row being built) is
/// borrowed, valid only during the callback that receives it (StateRepository.insert of a successor keeps its label).
template<TaskKind Kind>
void bind_successor_generator(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = SuccessorGenerator<Kind>;

    auto cls = nb::class_<T>(m, name.c_str());

    cls.def(nb::new_(&T::create), "task"_a, "execution_context"_a)
        .def(
            "applicable",
            [](T& self, SuccessorBuilder<DeterministicTag, Kind>& successor, const StateRepository<Kind>& state_repository)
            { return self.applicable(successor, state_repository); },
            "successor"_a,
            "state_repository"_a)
        .def(
            "applicable",
            [](T& self, SuccessorBuilder<NondeterministicTag, Kind>& successor, const StateRepository<Kind>& state_repository)
            { return self.applicable(successor, state_repository); },
            "successor"_a,
            "state_repository"_a)
        .def(
            "applicable",
            [](T& self, SuccessorBuilder<ProbabilisticTag, Kind>& successor, const StateRepository<Kind>& state_repository)
            { return self.applicable(successor, state_repository); },
            "successor"_a,
            "state_repository"_a)
        .def(
            "applicable",
            [](T& self, SuccessorBuilder<GeneralTag, Kind>& successor, const StateRepository<Kind>& state_repository)
            { return self.applicable(successor, state_repository); },
            "successor"_a,
            "state_repository"_a,
            "Whether the transition that gave a successor can happen, its states (read through `state_repository`) closed under "
            "the axioms: in a temporal task whether every open durative action's over-all condition holds; where nature acts "
            "the failed outcomes are dropped.")
        .def(
            "check_action_binding",
            [](T& self, const NodeForm<Kind>& node, formalism::ActionRowView binding) { return check_alone(self, urd::unpacked(node), binding); },
            "node"_a,
            "binding"_a)
        .def(
            "check_action_binding",
            [](T& self, const NodeForm<Kind>& node, formalism::ActionRowBuilderView binding) { return check_alone(self, urd::unpacked(node), binding); },
            "node"_a,
            "binding"_a,
            "Whether `binding` is applicable in the node's state (the applicable actions of its schema evaluated for it).");
}

}  // namespace tyr::planning

#endif
