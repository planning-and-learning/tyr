// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_DATALOG_MODULE_HPP_
#define TYR_PYTHON_DATALOG_MODULE_HPP_

#include <nanobind/nanobind.h>

namespace nb = nanobind;

namespace tyr::datalog
{

void bind_module_definitions(nb::module_& m);

}

#endif
