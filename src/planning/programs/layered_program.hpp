// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_PROGRAMS_LAYERED_PROGRAM_HPP_
#define TYR_SRC_PLANNING_PROGRAMS_LAYERED_PROGRAM_HPP_

#include "common.hpp"
#include "tyr/datalog/rule_mapping.hpp"
#include "tyr/datalog/static_literal_decomposition.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/declarations.hpp"

#include <memory>
#include <utility>

namespace tyr::planning
{

/// A Datalog program and the repository layer that holds it (over its task's repository).
struct LayeredProgram
{
    formalism::ProgramView<LiftedTag> program;
    formalism::RepositoryPtr repository;
};

/// Applies a program transformation, `pass(program, destination, rules) -> program`, in a layer over the source's: the
/// pass adds only its new records (the source's are found in the layers below, so the tables that refer to them stay
/// valid) and maps every source rule in `rules`.
template<typename Pass>
LayeredProgram transform(const LayeredProgram& source, datalog::RuleMapping& rules, Pass&& pass)
{
    auto repository = ygg::formalism::layer_over(source.repository);
    const auto program = std::forward<Pass>(pass)(source.program, *repository, rules);
    return { program, std::move(repository) };
}

inline auto decompose_static_literals_pass()
{
    return [](formalism::ProgramView<LiftedTag> program, formalism::Repository& destination, datalog::RuleMapping& rules)
    {
        auto result = datalog::StaticLiteralDecomposition {};
        const auto output = datalog::decompose_static_literals(program, destination, result);
        rules = std::move(result.rules);
        return output;
    };
}

}

#endif
