// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_PROGRAMS_LAYERED_PROGRAM_HPP_
#define TYR_SRC_PLANNING_PROGRAMS_LAYERED_PROGRAM_HPP_

#include "common.hpp"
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

/// Applies a program transformation, `pass(program, destination) -> {program, mapping}`, in a layer over the source's: the pass adds only its new records (the
/// source's are found in the layers below, so the tables that refer to them stay valid). Returns the program and what its source's rules are mapped to.
template<typename Pass>
auto transform(const LayeredProgram& source, Pass&& pass)
{
    auto repository = ygg::formalism::layer_over(source.repository);
    auto [program, mapping] = std::forward<Pass>(pass)(source.program, *repository);
    return std::pair(LayeredProgram { program, std::move(repository) }, std::move(mapping));
}

}

#endif
