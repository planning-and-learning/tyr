// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_TRANSLATOR_RENUMBER_VARIABLES_HPP_
#define TYR_DATALOG_TRANSLATOR_RENUMBER_VARIABLES_HPP_

#include "tyr/datalog/translator/split_rules.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/declarations.hpp"

#include <cstddef>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{

struct RuleSplitting
{
    using Rule = urd::index<formalism::Rule<LiftedTag>>;

    struct UsedProjection;

    /// Where a rule that replaces part of a split source rule binds the source rule's variables. Source rules share projection
    /// rules, so each use of one has its own.
    struct SourceBinding
    {
        /// The position of each of the rule's variables among the source rule's variables.
        urd::Store<urd::sequence<ygg::uint_t>> source_positions;
        /// The projections in the rule's body.
        urd::Store<urd::sequence<UsedProjection>> projections;
    };

    /// The atom of a projection in a rule's body, and the source binding of the projection rule that derives it.
    struct UsedProjection
    {
        urd::index<formalism::Atom<LiftedTag, formalism::DerivedTag>> atom;
        SourceBinding source_binding;
    };

    /// The source binding of a main rule, and the number of variables of its source rule.
    struct MainSourceBinding
    {
        size_t num_source_variables = 0;
        SourceBinding source_binding;
    };

    /// The rules that replace each source rule: the main rules of a split one, each deriving some of its heads, without those that
    /// already replace another source rule, or the rule itself.
    urd::Store<urd::map<Rule, urd::Store<urd::sequence<Rule>>>> rules;
    /// For every main rule of a split rule.
    urd::Store<urd::map<Rule, MainSourceBinding>> source_bindings;
};

struct RenumberedProgram
{
    formalism::ProgramView<LiftedTag> program;
    RuleSplitting splitting;
};

/// Writes the program with the splits of its rules into `repository`, a layer over the program's (adding only its new records). Each rule of a split gets
/// variables of its own, those of its body, since an evaluation also enumerates the unused ones. This makes equal rules of
/// different source rules the same rule, which can only lower the number of bindings.
[[nodiscard]] RenumberedProgram
renumber_variables(formalism::ProgramView<LiftedTag> program, const urd::Store<urd::sequence<RuleSplit>>& splits, formalism::Repository& repository);

}

#endif
