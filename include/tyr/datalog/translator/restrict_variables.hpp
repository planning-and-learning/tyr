// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_TRANSLATOR_RESTRICT_VARIABLES_HPP_
#define TYR_DATALOG_TRANSLATOR_RESTRICT_VARIABLES_HPP_

#include "tyr/datalog/translator/rule_mapping.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

namespace tyr::datalog
{

/// Writes the program into `repository`, a layer over the program's (adding only its new records), and adds to its rules, for each
/// variable of a positive static literal over several variables, a static literal over it alone: the objects that all of these literals
/// admit. The rules keep their meaning, and split_rules can keep the restriction in each rule with the variable.
///
/// Requires that the terms of each positive static literal with variables are different variables, as decompose_static_literals ensures.
[[nodiscard]] RewrittenProgram restrict_variables(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository);

}

#endif
