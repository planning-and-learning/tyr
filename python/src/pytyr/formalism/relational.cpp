// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"
#include "tyr/formalism/relational/plan_data.hpp"

#include <urd/python/bindings.hpp>
#include <urd/python/ranges.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::formalism
{

void bind_relational(nb::module_& m)
{
    ygg::bind_unsigned_integer<relational::ColumnSlice>(m, "ColumnSlice");
    urd::python::bind_data<relational::ProjectionPlan>(m);
    urd::python::bind_data<relational::JoinPlan>(m);
    urd::python::bind_data<relational::SetPlan>(m);
    urd::python::bind_data<relational::SelectEqualPlan>(m);
    urd::python::bind_data<relational::SelectValuePlan>(m);
}

}  // namespace tyr::formalism
