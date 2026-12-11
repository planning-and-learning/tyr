// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"

#include <nanobind/nanobind.h>
#include <tyr/formalism/duration.hpp>
#include <urd/python/bindings.hpp>

namespace tyr::formalism
{

void bind_duration(nb::module_& m)
{
    // ?duration in a function expression: the duration of the durative action the expression belongs to.
    auto cls = nb::class_<Duration>(m, "Duration").def(nb::init<>());
    urd::python::add_comparison(cls);
    urd::python::add_hash(cls);
    urd::python::add_print(cls);
}

}  // namespace tyr::formalism
