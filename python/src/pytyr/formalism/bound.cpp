// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"

#include <nanobind/nanobind.h>
#include <tyr/formalism/bound.hpp>
#include <urd/python/bindings.hpp>

namespace tyr::formalism
{

void bind_bound(nb::module_& m)
{
    // A bound on a value: value, and whether it excludes the value (< or > in a duration constraint).
    auto bound = nb::class_<Bound>(m, "Bound");
    urd::python::bind_fields(bound);
    // Compared and hashed as C++ compares it: by value, then strictness.
    urd::python::add_comparison(bound);
    urd::python::add_hash(bound);
}

}  // namespace tyr::formalism
