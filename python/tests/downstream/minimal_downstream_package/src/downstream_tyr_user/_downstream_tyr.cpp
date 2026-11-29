// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include <nanobind/nanobind.h>
#include <tyr/formalism/repository.hpp>
#include <yggdrasil/core/config.hpp>

namespace nb = nanobind;

namespace
{
[[maybe_unused]] [[gnu::used]] void link_planning_view_methods(tyr::formalism::TaskView<tyr::LiftedTag> task,
                                                               tyr::formalism::FDRFactView<tyr::formalism::FluentTag> fact)
{
    static_cast<void>(task.goal());
    static_cast<void>(fact.atom());
}
}

NB_MODULE(_downstream_tyr, m)
{
    m.def("float_t_size", [] { return sizeof(ygg::float_t); });
    m.def("multiply", [](int lhs, int rhs) { return lhs * rhs; });
}
