// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"
#include "pytyr/formalism/conversions.hpp"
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

/// A metric and its expression's operators (MetricUnaryOperator, MetricBinaryOperator, MetricMultiOperator).
void bind_metric(nb::module_& m, RepositoryBinding& repository)
{
    boost::mp11::mp_for_each<boost::mp11::mp_transform<boost::mp11::mp_identity, MetricExpressionTypes>>(
        [&]<typename K>(boost::mp11::mp_identity<K> /*kind*/)
        {
            urd::python::bind_record<K, Repository>(m);
            python::bind_insert<K>(repository);
        });
    urd::python::bind_record<Metric, Repository>(m);
    python::bind_insert<Metric>(repository);
}

}  // namespace tyr::formalism
