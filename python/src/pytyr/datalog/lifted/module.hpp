// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_DATALOG_LIFTED_MODULE_HPP_
#define TYR_PYTHON_DATALOG_LIFTED_MODULE_HPP_

#include "../module.hpp"

#include <nanobind/nanobind.h>

namespace tyr::datalog
{

void bind_lifted_module_definitions(nb::module_& m);

}

#endif
