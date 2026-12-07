// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The conversions from Python of the formalism repository's builders (conversions.hpp), of its kinds 0..75 (the rest in
// conversions_1.cpp: split by kind, as the repository's sources are, so that neither is the heaviest of the bindings).

#include "pytyr/formalism/conversions.hpp"

#include <boost/preprocessor/repetition/repeat_from_to.hpp>

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers): the numbers are what these assertions check
static_assert(boost::mp11::mp_size<tyr::python::FormalismKinds>::value == 101, "conversions_*.cpp: the kinds' count");
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers)
BOOST_PP_REPEAT_FROM_TO(0, 50, URD_PYTHON_CONVERSIONS_AT, (, tyr::formalism::Repository, tyr::python::FormalismKinds))
