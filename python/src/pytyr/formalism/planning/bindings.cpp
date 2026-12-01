// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"

#include "pytyr/module.hpp"

#include <nanobind/stl/optional.h>
#include <new>
#include <optional>
#include <tyr/formalism/repository.hpp>

namespace tyr::formalism
{

void bind_planning_formalism(nb::module_& m)
{
    auto repository = RepositoryBinding(m, "Repository");
    // A layer over `parent_repository` (kept alive by it).
    repository.def(
        "__init__",
        [](Repository* self, const Repository* parent_repository) { new (self) Repository(parent_repository); },
        nb::arg("parent_repository") = nullptr,
        nb::keep_alive<1, 2>());
    bind_row(m, repository);
    bind_predicate(m, repository);
    bind_atom(m, repository);
    bind_literal(m, repository);
    bind_fdr_variable(m, repository);
    bind_invariant(m, repository);
    bind_function_term(m, repository);
    bind_function_term_value(m, repository);
    bind_unary_operator(m, repository);
    bind_binary_operator(m, repository);
    bind_multi_operator(m, repository);
    bind_conjunctive_condition(m, repository);
    bind_numeric_effect(m, repository);
    bind_conjunctive_effect(m, repository);
    bind_choice_effect(m, repository);
    bind_constraint(m, repository);
    bind_ground_constraint(m, repository);
    bind_conditional_effect(m, repository);
    bind_action(m, repository);
    bind_axiom(m, repository);
    bind_metric(m, repository);
    bind_domain(m, repository);
    bind_task(m, repository);
    bind_fdr_fact(m, repository);
    bind_object(m, repository);
    bind_variable(m, repository);
    bind_parameters(m, repository);
    bind_function(m, repository);
}

}  // namespace tyr::formalism
