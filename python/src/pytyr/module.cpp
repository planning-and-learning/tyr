// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "module.hpp"

#include "datalog/module.hpp"
#include "formalism/module.hpp"
#include "planning/module.hpp"

#include <nanobind/nanobind.h>

namespace tyr
{

void bind_module_definitions(nb::module_& m)
{
    auto formalism_module = m.def_submodule("formalism", "The formalisms tyr works on: planning tasks and Datalog programs, as the C++ library builds them.");
    formalism::bind_module_definitions(formalism_module);

    auto datalog_module = m.def_submodule("datalog", "Datalog programs and their evaluation.");
    datalog::bind_module_definitions(datalog_module);

    auto planning_module = m.def_submodule("planning", "Planning: tasks, states and the search algorithms.");
    planning::bind_module_definitions(planning_module);
}

}  // namespace tyr
