// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "module.hpp"

#include "bindings.hpp"
#include "datalog/bindings.hpp"
#include "planning/module.hpp"
#include "pytyr/module.hpp"

#include <nanobind/nanobind.h>

namespace tyr::formalism
{
void bind_module_definitions(nb::module_& m)
{
    bind_formalism(m);

    bind_planning_module_definitions(m);

    // After planning: datalog binds its rules and programs on planning's repository class.
    bind_datalog_formalism(m);

    bind_serialization();
}

}  // namespace tyr::formalism
