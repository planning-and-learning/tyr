// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"
#include "pytyr/formalism/conversions.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <tyr/formalism/datalog/declarations.hpp>
#include <urd/python/bindings.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::formalism
{

void bind_rule_cost(nb::module_& m, RepositoryBinding& repository)
{
    urd::python::bind_record<RuleCost<LiftedTag>, Repository>(m);
    python::bind_insert<RuleCost<LiftedTag>>(repository);
    urd::python::bind_record<RuleCost<GroundTag>, Repository>(m);
    python::bind_insert<RuleCost<GroundTag>>(repository);
}

}  // namespace tyr::formalism
