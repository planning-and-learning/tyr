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

namespace
{
/// The records of nature's choices of every environment of T: its outcomes and choices (oneofs, probabilistic effects),
/// each bound under its name (Outcome<T, E>: OutcomeLiftedNondeterministic, ...).
template<TaskKind T>
void bind_choice_effect_kind(nb::module_& m, RepositoryBinding& repository)
{
    boost::mp11::mp_for_each<boost::mp11::mp_transform<
        boost::mp11::mp_identity,
        boost::mp11::mp_append<OutcomeTypes<T>, ChoiceTypes<T>>>>(
        [&]<typename K>(boost::mp11::mp_identity<K> /*kind*/)
        {
            urd::python::bind_record<K, Repository>(m);
            python::bind_insert<K>(repository);
        });
}
}  // namespace

void bind_choice_effect(nb::module_& m, RepositoryBinding& repository)
{
    bind_choice_effect_kind<LiftedTag>(m, repository);
    bind_choice_effect_kind<GroundTag>(m, repository);

    urd::python::bind_record<TimedLiteral, Repository>(m);
    python::bind_insert<TimedLiteral>(repository);

    // PPDDL's initial outcomes.
    urd::python::bind_record<InitialOutcome, Repository>(m);
    python::bind_insert<InitialOutcome>(repository);
}

}  // namespace tyr::formalism
