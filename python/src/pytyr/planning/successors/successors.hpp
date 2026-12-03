// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_PLANNING_SUCCESSORS_SUCCESSORS_HPP_
#define TYR_PYTHON_PLANNING_SUCCESSORS_SUCCESSORS_HPP_

#include "pytyr/planning/module.hpp"

#include <nanobind/nanobind.h>
#include <tyr/planning/declarations.hpp>
#include <tyr/planning/states/state_repository.hpp>
#include <tyr/planning/successors/transition_builder.hpp>
#include <tyr/planning/successors/transition_view.hpp>
#include <urd/python/bindings.hpp>
#include <urd/python/owner.hpp>
#include <yggdrasil/formalism/row_builder.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{

/// A transition's label as records (S4): its builder and views (its record is bound once, for both kinds), alike in every
/// environment.
template<TaskKind Kind>
void bind_successors(nb::module_& m)
{
    using Repository = StateRepository<Kind>;
    boost::mp11::mp_for_each<boost::mp11::mp_list<ActionTransition, EndTransition, TimedLiteralTransition, InitialTransition, TransitionVariant>>(
        [&]<typename T>(T)
        {
            urd::python::bind_builder<T, Repository>(m);
            urd::python::bind_view<urd::index_view<T, Repository>>(m);
            urd::python::bind_record_views<T, Repository>(m);
        });
    bind_successor_serialization<Kind>();
}

}  // namespace tyr::planning

#endif
