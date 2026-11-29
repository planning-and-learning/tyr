// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_STATIC_RULE_FILTER_HPP_
#define TYR_DATALOG_STATIC_RULE_FILTER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

namespace tyr::datalog
{

/// The program without the rules its static facts can never apply, written into `repository`, a layer over the
/// program's: the kept rules are the program's, as they are.
formalism::ProgramView<GroundTag> remove_statically_inapplicable_rules(formalism::ProgramView<GroundTag> program, formalism::Repository& repository);

}

#endif
