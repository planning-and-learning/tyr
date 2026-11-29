// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"

#include <nanobind/nanobind.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <tyr/formalism/parameter_index.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::formalism
{

void bind_parameter(nb::module_& m) { ygg::bind_unsigned_integer<ParameterIndex>(m, "ParameterIndex"); }

}  // namespace tyr::formalism
