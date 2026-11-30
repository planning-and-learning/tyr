// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_UNIFICATION_TERM_OPERATIONS_HPP_
#define TYR_FORMALISM_UNIFICATION_TERM_OPERATIONS_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/parameter_position.hpp"

#include <cista/containers/variant.h>
#include <urd/elements/index.hpp>

namespace tyr::formalism::unification
{

inline bool is_parameter(const Term& term) { return holds_alternative<ParameterPosition>(term); }

inline bool is_object(const Term& term) { return holds_alternative<urd::index<Object>>(term); }

inline ParameterPosition parameter(const Term& term) { return std::get<ParameterPosition>(term); }

inline urd::index<Object> object(const Term& term) { return std::get<urd::index<Object>>(term); }

}

#endif
