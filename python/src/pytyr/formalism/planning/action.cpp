// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"
#include "pytyr/formalism/conversions.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11/algorithm.hpp>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <tyr/formalism/planning/declarations.hpp>
#include <tyr/formalism/planning/formatter.hpp>
#include <urd/python/bindings.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::formalism
{

/// The actions and durative actions of every environment, and what holds any of them (ActionVariant<T>); before them, what
/// a durative action holds in place (its duration's bounds, its timed effects).
void bind_action(nb::module_& m, RepositoryBinding& repository)
{
    boost::mp11::mp_for_each<boost::mp11::mp_list<DurationBounds<LiftedTag>, DurationBounds<GroundTag>, TimedEffect<LiftedTag>, TimedEffect<GroundTag>>>(
        [&]<typename K>(K /*kind*/)
        {
            urd::python::bind_data<K>(m);
            urd::python::bind_builder<K, Repository>(m);
            urd::python::bind_view<urd::borrowed_view<K, Repository>>(m);
        });
    boost::mp11::mp_for_each<boost::mp11::mp_transform<boost::mp11::mp_identity,
                                                       boost::mp11::mp_append<ActionTypes<LiftedTag>,
                                                                              DurativeActionTypes<LiftedTag>,
                                                                              ActionTypes<GroundTag>,
                                                                              DurativeActionTypes<GroundTag>,
                                                                              boost::mp11::mp_list<ActionVariant<LiftedTag>, ActionVariant<GroundTag>>>>>(
        [&]<typename K>(boost::mp11::mp_identity<K> /*kind*/)
        {
            urd::python::bind_record<K, Repository>(m);
            python::bind_insert<K>(repository);
        });
}

}  // namespace tyr::formalism
