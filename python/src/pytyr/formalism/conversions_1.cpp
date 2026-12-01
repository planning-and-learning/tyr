// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The conversions from Python of the formalism repository's builders (conversions.hpp), of its kinds 76..150
// (conversions_0.cpp the others).

#include "pytyr/formalism/conversions.hpp"

#include <boost/preprocessor/repetition/repeat_from_to.hpp>

BOOST_PP_REPEAT_FROM_TO(50, 101, URD_PYTHON_CONVERSIONS_AT, (, tyr::formalism::Repository, tyr::python::FormalismKinds))
