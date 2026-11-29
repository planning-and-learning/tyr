// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_STATIC_LITERAL_DECOMPOSITION_HPP_
#define TYR_DATALOG_STATIC_LITERAL_DECOMPOSITION_HPP_

#include "tyr/datalog/rule_mapping.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>

namespace tyr::datalog
{

struct StaticLiteralDecomposition
{
    using Rule = urd::index<formalism::Rule<LiftedTag>>;

    /// Rewritten rules keep the variables of their source rules.
    RuleMapping rules;
};

/// Writes the program into `repository`, a layer over the program's (adding only its new records), and replaces each positive static literal over three or more
/// variables whose atoms are exactly the join of their pairwise projections (a join dependency, e.g. when one argument determines the others) by one new static
/// literal per pair of its variables, and each positive static literal over one or two variables whose atom has constants or repeated variables by a literal
/// over just its variables. The rules keep their meaning, and the consistency graph, which encodes pairs of argument positions, then checks these literals
/// completely instead of leaving them to an exact check per binding.
formalism::ProgramView<LiftedTag>
decompose_static_literals(formalism::ProgramView<LiftedTag> program, formalism::Repository& repository, StaticLiteralDecomposition& result);

}

#endif
