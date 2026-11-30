// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"

#include <fmt/format.h>
#include <nanobind/nanobind.h>
#include <tyr/formalism/duration.hpp>

namespace tyr::formalism
{

void bind_duration(nb::module_& m)
{
    // ?duration in a function expression: the duration of the durative action the expression belongs to.
    nb::class_<Duration>(m, "Duration")
        .def(nb::init<>())
        .def("__eq__", [](const Duration& lhs, const Duration& rhs) { return lhs == rhs; })
        .def("__hash__", [](const Duration&) { return 0; })
        .def("__str__", [](const Duration& self) { return fmt::format("{}", self); })
        .def("__repr__", [](const Duration& self) { return fmt::format("{}", self); });
}

}  // namespace tyr::formalism
