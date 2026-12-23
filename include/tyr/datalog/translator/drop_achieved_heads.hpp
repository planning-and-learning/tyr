// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_TRANSLATOR_DROP_ACHIEVED_HEADS_HPP_
#define TYR_DATALOG_TRANSLATOR_DROP_ACHIEVED_HEADS_HPP_

#include "tyr/datalog/translator/rule_mapping.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

namespace tyr::datalog
{

/// Writes the program into `repository`, a layer over the program's (adding only its new records), without the heads that are positive literals of their rule's
/// body: the rule derives such an atom only after the atom itself, and never at a lower cost. A rule that has only such heads is dropped, and has no
/// entry in the mapping.
[[nodiscard]] RewrittenProgram drop_achieved_heads(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository);

}

#endif
