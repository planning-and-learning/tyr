/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */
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
    // A label's binding being built (a borrowed binding copied), read through the repository of its label.
    urd::python::bind_view<
        urd::borrowed_view<ygg::Row<formalism::Action<LiftedTag>>, Repository, urd::builder<ygg::Row<formalism::Action<LiftedTag>>, Repository>>>(m);
    urd::python::bind_builder<Transition, Repository>(m);
    urd::python::bind_view<urd::index_view<Transition, Repository>>(m);
    urd::python::bind_record_views<Transition, Repository>(m);
    bind_successor_serialization<Kind>();
}

}  // namespace tyr::planning

#endif
