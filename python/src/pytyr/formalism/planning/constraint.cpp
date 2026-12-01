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

/// PDDL 3's preferences (what is-violated reads), the formulas over the state trajectory of lifted tasks and their
/// monitors (the ground tasks' in ground_constraint.cpp).
void bind_constraint(nb::module_& m, RepositoryBinding& repository)
{
    boost::mp11::mp_for_each<
        boost::mp11::mp_transform<boost::mp11::mp_identity, boost::mp11::mp_append<boost::mp11::mp_list<Preference>, ConstraintTypes<LiftedTag>>>>(
        [&]<typename K>(boost::mp11::mp_identity<K> /*kind*/)
        {
            urd::python::bind_record<K, Repository>(m);
            python::bind_insert<K>(repository);
        });
    urd::python::bind_record<Monitor<LiftedTag>, Repository>(m);
    python::bind_insert<Monitor<LiftedTag>>(repository);
}

}  // namespace tyr::formalism
