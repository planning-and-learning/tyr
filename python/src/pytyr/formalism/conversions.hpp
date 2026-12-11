// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef PYTYR_FORMALISM_CONVERSIONS_HPP_
#define PYTYR_FORMALISM_CONVERSIONS_HPP_

// The conversions from Python of the formalism repository's builders (urd::python::detail::conversions): declared here,
// instantiated once in formalism/conversions.cpp, so that a source that binds a builder compiles its own kind's conversions only,
// not those of every kind its children reach (brokkr's template rule T5).

#include "pytyr/module.hpp"

#include <nanobind/nanobind.h>
#include <tyr/formalism/declarations.hpp>
#include <tyr/formalism/repository.hpp>
#include <urd/python/conversion_instantiations.hpp>
#include <yggdrasil/formalism/builder.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::python
{
using FormalismKinds = tyr::formalism::Repository::SymbolTypes;

/// Binds repository.insert(data), repository.insert(builder) and repository.view(key) of T (ygg::bind_insert,
/// ygg::bind_insert_builder through a formalism Builder).
template<typename T>
void bind_insert(nanobind::class_<tyr::formalism::Repository>& repository)
{
    ygg::bind_insert<T>(repository);
    ygg::bind_insert_builder<T, tyr::formalism::Builder>(repository);
}
}

URD_PYTHON_CONVERSIONS(extern, tyr::formalism::Repository, tyr::python::FormalismKinds, 101)

#endif
