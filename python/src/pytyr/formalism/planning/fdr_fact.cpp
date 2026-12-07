// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"
#include "pytyr/formalism/conversions.hpp"
#include "tyr/formalism/repository.hpp"

#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <tyr/formalism/declarations.hpp>
#include <tyr/formalism/planning/declarations.hpp>
#include <tyr/formalism/planning/formatter.hpp>
#include <urd/elements/view.hpp>
#include <urd/python/bindings.hpp>
#include <yggdrasil/formatting/formatter.hpp>

namespace tyr::formalism
{

namespace
{
/// A fact's view: borrowed (a stored fact) or owning (a state's, computed on the fly).
template<typename V>
void bind_fdr_fact_view(nb::module_& m)
{ urd::python::bind_view<V>(m); }
}  // namespace

void bind_fdr_fact(nb::module_& m, RepositoryBinding& /*repository*/)
{
    urd::python::bind_data<FDRFact<FluentTag>>(m);
    urd::python::bind_builder<FDRFact<FluentTag>, Repository>(m);
    bind_fdr_fact_view<FDRFactView<FluentTag>>(m);
    bind_fdr_fact_view<urd::owning_view<FDRFact<FluentTag>, Repository>>(m);
}

}  // namespace tyr::formalism
