// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_FORMALISM_DATALOG_BINDINGS_HPP_
#define TYR_PYTHON_FORMALISM_DATALOG_BINDINGS_HPP_

#include "pytyr/formalism/module.hpp"
#include "tyr/formalism/declarations.hpp"

#include <nanobind/nanobind.h>
#include <tyr/formalism/datalog/declarations.hpp>

namespace tyr::formalism
{

using RepositoryBinding = nb::class_<Repository>;

/// Rules, their bodies and costs, and programs; their insert on the repository bound by bind_planning_formalism, which is bound first.
void bind_datalog_formalism(nb::module_& m);

void bind_rule_body(nb::module_& m, RepositoryBinding& repository);

void bind_rule_cost(nb::module_& m, RepositoryBinding& repository);
void bind_rule(nb::module_& m, RepositoryBinding& repository);
void bind_program(nb::module_& m, RepositoryBinding& repository);

}  // namespace tyr::formalism

#endif
