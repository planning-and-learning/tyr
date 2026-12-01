// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_FORMALISM_PLANNING_BINDINGS_HPP_
#define TYR_PYTHON_FORMALISM_PLANNING_BINDINGS_HPP_

#include "module.hpp"

#include <nanobind/nanobind.h>
#include <tyr/formalism/declarations.hpp>

namespace tyr::formalism
{

using RepositoryBinding = nb::class_<Repository>;

void bind_planning_formalism(nb::module_& m);
void bind_parser(nb::module_& m);

void bind_row(nb::module_& m, RepositoryBinding& repository);
void bind_predicate(nb::module_& m, RepositoryBinding& repository);
void bind_function(nb::module_& m, RepositoryBinding& repository);
void bind_object(nb::module_& m, RepositoryBinding& repository);
void bind_variable(nb::module_& m, RepositoryBinding& repository);
void bind_parameters(nb::module_& m, RepositoryBinding& repository);
void bind_atom(nb::module_& m, RepositoryBinding& repository);
void bind_literal(nb::module_& m, RepositoryBinding& repository);
void bind_function_term(nb::module_& m, RepositoryBinding& repository);
void bind_function_term_value(nb::module_& m, RepositoryBinding& repository);
void bind_unary_operator(nb::module_& m, RepositoryBinding& repository);
void bind_binary_operator(nb::module_& m, RepositoryBinding& repository);
void bind_multi_operator(nb::module_& m, RepositoryBinding& repository);
void bind_numeric_effect(nb::module_& m, RepositoryBinding& repository);
void bind_action(nb::module_& m, RepositoryBinding& repository);
void bind_axiom(nb::module_& m, RepositoryBinding& repository);
void bind_conditional_effect(nb::module_& m, RepositoryBinding& repository);
void bind_conjunctive_condition(nb::module_& m, RepositoryBinding& repository);
void bind_conjunctive_effect(nb::module_& m, RepositoryBinding& repository);
void bind_choice_effect(nb::module_& m, RepositoryBinding& repository);
void bind_constraint(nb::module_& m, RepositoryBinding& repository);
void bind_ground_constraint(nb::module_& m, RepositoryBinding& repository);
void bind_metric(nb::module_& m, RepositoryBinding& repository);
void bind_domain(nb::module_& m, RepositoryBinding& repository);
void bind_task(nb::module_& m, RepositoryBinding& repository);
void bind_fdr_variable(nb::module_& m, RepositoryBinding& repository);
void bind_invariant(nb::module_& m, RepositoryBinding& repository);
void bind_fdr_fact(nb::module_& m, RepositoryBinding& repository);
void bind_variable_domains(nb::module_& m);

namespace invariant
{
void bind_invariants(nb::module_& m);
}

}  // namespace tyr::formalism

#endif
