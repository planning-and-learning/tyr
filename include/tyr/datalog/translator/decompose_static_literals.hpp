// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_TRANSLATOR_DECOMPOSE_STATIC_LITERALS_HPP_
#define TYR_DATALOG_TRANSLATOR_DECOMPOSE_STATIC_LITERALS_HPP_

#include "tyr/datalog/translator/rule_mapping.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

namespace tyr::datalog
{

/// Writes the program into `repository`, a layer over the program's (adding only its new records), with other positive static literals:
/// - One over three or more variables, two of which determine the others, each even by one of the two, becomes one literal for each pair of its variables.
///   Together they say the same, and the consistency graph, which encodes pairs of argument positions, checks them completely instead of leaving the literal to
///   an exact check per binding.
/// - Any other one with constants or repeated variables becomes a literal over just its variables.
/// The terms of every positive static literal with variables are then different variables. Rewritten rules keep the variables of their source rules.
[[nodiscard]] RewrittenProgram decompose_static_literals(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository);

}

#endif
