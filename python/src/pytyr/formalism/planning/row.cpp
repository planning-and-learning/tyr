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

#include "bindings.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11/algorithm.hpp>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <tyr/formalism/declarations.hpp>
#include <tyr/formalism/formatter.hpp>
#include <tyr/formalism/planning/action_view.hpp>
#include <tyr/formalism/planning/axiom_view.hpp>
#include <urd/python/bindings.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::formalism
{

void bind_row(nb::module_& m, RepositoryBinding& repository)
{
    // The rows of each relation: its key (its relation's index, then its own there), bind_record and its insert.
    boost::mp11::mp_for_each<boost::mp11::mp_transform<boost::mp11::mp_identity,
                                                       boost::mp11::mp_list<Predicate<StaticTag>,
                                                                            Predicate<FluentTag>,
                                                                            Predicate<DerivedTag>,
                                                                            Function<StaticTag>,
                                                                            Function<FluentTag>,
                                                                            Function<AuxiliaryTag>,
                                                                            Action<LiftedTag>,
                                                                            Axiom<LiftedTag>>>>(
        [&]<typename Relation>(boost::mp11::mp_identity<Relation> /*relation*/)
        {
            urd::python::bind_index<urd::key<Relation, ygg::Row<Relation>>>(m);
            urd::python::bind_record<ygg::Row<Relation>, Repository>(m);
            ygg::bind_insert<ygg::Row<Relation>>(repository);
        });
    // An action binding being built, read through the repository: what a lifted successor generator hands out (borrowed).
    urd::python::bind_view<ActionRowBuilderView>(m);
    // An action binding held as a record of its own (a label's binding not interned).
    urd::python::bind_view<urd::borrowed_view<ygg::Row<Action<LiftedTag>>, Repository, urd::data<ygg::Row<Action<LiftedTag>>>>>(m);
}

}  // namespace tyr::formalism
