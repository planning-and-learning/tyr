// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"
#include "pytyr/formalism/conversions.hpp"
#include "pytyr/formalism/planning/bindings.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11/algorithm.hpp>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <tyr/formalism/declarations.hpp>
#include <tyr/formalism/planning/formatter.hpp>
#include <urd/elements/view.hpp>
#include <urd/python/bindings.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::formalism
{

void bind_literal(nb::module_& m, RepositoryBinding& /*repository*/)
{
    boost::mp11::mp_for_each<boost::mp11::mp_transform<boost::mp11::mp_identity,
                                                       boost::mp11::mp_list<Literal<LiftedTag, StaticTag>,
                                                                            Literal<LiftedTag, FluentTag>,
                                                                            Literal<LiftedTag, DerivedTag>,
                                                                            Literal<GroundTag, StaticTag>,
                                                                            Literal<GroundTag, FluentTag>,
                                                                            Literal<GroundTag, DerivedTag>>>>(
        [&]<typename K>(boost::mp11::mp_identity<K> /*kind*/)
        {
            urd::python::bind_data<K>(m);
            urd::python::bind_view<urd::owning_view<K, Repository>>(m);
        });
}

}  // namespace tyr::formalism
