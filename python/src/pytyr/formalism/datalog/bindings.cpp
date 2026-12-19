// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"

#include "pytyr/module.hpp"
#include "tyr/formalism/declarations.hpp"

#include <nanobind/nanobind.h>
#include <tyr/formalism/repository.hpp>

namespace tyr::formalism
{

void bind_datalog_formalism(nb::module_& m)
{
    auto repository = nb::borrow<RepositoryBinding>(nb::type<Repository>());
    bind_rule_body(m, repository);
    bind_rule_cost(m, repository);
    bind_rule(m, repository);
    bind_program(m, repository);
}

}  // namespace tyr::formalism
