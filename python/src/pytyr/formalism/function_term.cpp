// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"
#include "pytyr/formalism/conversions.hpp"
#include "pytyr/formalism/planning/bindings.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <boost/mp11/algorithm.hpp>
#include <concepts>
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

void bind_function_term(nb::module_& m, RepositoryBinding& repository)
{
    boost::mp11::mp_for_each<boost::mp11::mp_transform<boost::mp11::mp_identity,
                                                       boost::mp11::mp_list<FunctionTerm<LiftedTag, StaticTag>,
                                                                            FunctionTerm<LiftedTag, FluentTag>,
                                                                            FunctionTerm<LiftedTag, TotalCostTag>,
                                                                            FunctionTerm<LiftedTag, TotalTimeTag>,
                                                                            FunctionTerm<GroundTag, StaticTag>,
                                                                            FunctionTerm<GroundTag, FluentTag>,
                                                                            FunctionTerm<GroundTag, TotalCostTag>,
                                                                            FunctionTerm<GroundTag, TotalTimeTag>>>>(
        [&]<typename K>(boost::mp11::mp_identity<K> /*kind*/)
        {
            urd::python::bind_record<K, Repository>(m);
            python::bind_insert<K>(repository);
        });
}

}  // namespace tyr::formalism
