// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_FORMALISM_BINDINGS_HPP_
#define TYR_PYTHON_FORMALISM_BINDINGS_HPP_

#include "module.hpp"

#include <nanobind/nanobind.h>

namespace tyr::formalism
{

void bind_formalism(nb::module_& m);

void bind_parameter(nb::module_& m);

void bind_bound(nb::module_& m);
void bind_duration(nb::module_& m);
void bind_relational(nb::module_& m);

}  // namespace tyr::formalism

#endif
