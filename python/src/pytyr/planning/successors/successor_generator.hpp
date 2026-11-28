/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_PYTHON_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_HPP_
#define TYR_PYTHON_PLANNING_SUCCESSORS_SUCCESSOR_GENERATOR_HPP_

#include "pytyr/planning/module.hpp"

#include <cstdint>
#include <memory>
#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/shared_ptr.h>
#include <optional>
#include <string>
#include <type_traits>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/nodes/node_view.hpp>
#include <tyr/planning/successors/ground/successor_generator.hpp>
#include <tyr/planning/successors/lifted/successor_generator.hpp>
#include <tyr/planning/successors/transition_label.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>
#include <utility>
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::planning
{

/// The successor generator and what is alike in every environment: a transition's label and interning a binding. A
/// lifted binding (a row being built) is borrowed, valid only during the callback that receives it
/// (intern_action_binding keeps one).
template<TaskKind Kind>
void bind_successor_generator(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using T = SuccessorGenerator<Kind>;

    auto cls = nb::class_<T>(m, name.c_str());

    // NOLINTNEXTLINE(performance-unnecessary-value-param): moved into the lifted generator's constructor, which takes it by value
    cls.def(nb::new_([](TaskPtr<Kind> task, ygg::ExecutionContextPtr execution_context)
                     { return std::make_shared<T>(std::move(task), std::move(execution_context)); }),
            "task"_a,
            "execution_context"_a)
        .def("features", &T::features, "What its task asks of an environment: oneof, probabilistic effects, temporal.")
        .def(
            "check_action_binding",
            [](T& self, const NodeBuilderView<Kind>& node, formalism::ActionRowView binding) { return self.check_action_binding(node, binding); },
            "node"_a,
            "binding"_a)
        .def(
            "check_action_binding",
            [](T& self, const NodeBuilderView<Kind>& node, formalism::ActionRowBuilderView binding) { return self.check_action_binding(node, binding); },
            "node"_a,
            "binding"_a)
        .def("validate_action_binding", [](T& self, ActionBindingView<Kind> binding) { self.validate_action_binding(binding); }, "binding"_a);

    cls.def("ground_action", &T::ground_action, "binding"_a);

    if constexpr (std::is_same_v<Kind, LiftedTag>)
        cls.def("get_action_program", &T::get_action_program, nb::rv_policy::reference_internal);

    // A transition's label: its binding borrowed (a lifted one valid only during the callback that receives it).
    nb::class_<TransitionLabel<Kind>>(m, "TransitionLabel")
        .def(
            "__init__",
            [](TransitionLabel<Kind>* self, TransitionKind kind, std::optional<ActionBindingView<Kind>> binding, std::uint32_t open)
            { new (self) TransitionLabel<Kind> { kind, binding, open }; },
            "kind"_a,
            "binding"_a = nb::none(),
            "open"_a = 0)
        .def_prop_ro("kind", [](const TransitionLabel<Kind>& self) { return self.kind; })
        .def_prop_ro("binding", [](const TransitionLabel<Kind>& self) { return self.binding; })
        .def_prop_ro("open", [](const TransitionLabel<Kind>& self) { return self.open; });

    // Interning a binding, alike in every environment (tyr/planning/successors/transition_label.hpp), as C++ names it.
    m.def(
        "intern_action_binding",
        [](T& generator, ActionBindingView<Kind> binding)
        {
            auto builder = formalism::Builder {};
            return tyr::planning::intern_action_binding(generator, builder, binding);
        },
        "generator"_a,
        "binding"_a);
}

}  // namespace tyr::planning

#endif
