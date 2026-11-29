// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"
#include "pytyr/formalism/conversions.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11/algorithm.hpp>
#include <nanobind/nanobind.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <urd/elements/index.hpp>
#include <urd/python/bindings.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::formalism
{

void bind_rule(nb::module_& m, RepositoryBinding& repository)
{
    boost::mp11::mp_for_each<boost::mp11::mp_transform<boost::mp11::mp_identity, boost::mp11::mp_list<Rule<LiftedTag>, Rule<GroundTag>>>>(
        [&]<typename K>(boost::mp11::mp_identity<K> /*kind*/)
        {
            urd::python::bind_record<K, Repository>(m);
            python::bind_insert<K>(repository);
        });

    // The rows of lifted rules.
    urd::python::bind_index<urd::key<Rule<LiftedTag>, ygg::Row<Rule<LiftedTag>>>>(m);
    urd::python::bind_record<ygg::Row<Rule<LiftedTag>>, Repository>(m);
    ygg::bind_insert<ygg::Row<Rule<LiftedTag>>>(repository);
}

}  // namespace tyr::formalism
