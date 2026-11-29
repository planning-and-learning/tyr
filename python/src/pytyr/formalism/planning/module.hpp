// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_FORMALISM_PLANNING_MODULE_HPP_
#define TYR_PYTHON_FORMALISM_PLANNING_MODULE_HPP_

#include "pytyr/module.hpp"

#include <nanobind/nanobind.h>

namespace nb = nanobind;

namespace tyr::formalism
{

void bind_planning_module_definitions(nb::module_& m);

}  // namespace tyr::formalism

#endif
