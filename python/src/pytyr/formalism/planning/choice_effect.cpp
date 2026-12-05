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

void bind_choice_effect(nb::module_& m, RepositoryBinding& repository)
{
    // Nature's choices of every environment: outcomes and choices (oneofs, probabilistic effects), each under its name
    // (Outcome<T, E>: OutcomeLiftedNondeterministic, ...).
    boost::mp11::mp_for_each<
        boost::mp11::mp_transform<boost::mp11::mp_identity,
                                  boost::mp11::mp_append<OutcomeTypes<LiftedTag>, ChoiceTypes<LiftedTag>, OutcomeTypes<GroundTag>, ChoiceTypes<GroundTag>>>>(
        [&]<typename K>(boost::mp11::mp_identity<K> /*kind*/)
        {
            urd::python::bind_record<K, Repository>(m);
            python::bind_insert<K>(repository);
        });

    urd::python::bind_record<TimedLiteral, Repository>(m);
    python::bind_insert<TimedLiteral>(repository);

    // PPDDL's initial outcomes.
    urd::python::bind_record<InitialOutcome, Repository>(m);
    python::bind_insert<InitialOutcome>(repository);
}

}  // namespace tyr::formalism
