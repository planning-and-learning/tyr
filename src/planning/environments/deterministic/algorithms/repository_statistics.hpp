// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_REPOSITORY_STATISTICS_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_REPOSITORY_STATISTICS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/states/state_repository.hpp"

#include <yggdrasil/formalism/declarations.hpp>

namespace tyr::planning::detail
{

template<TaskKind Kind>
void snapshot_state_repository_statistics(const StateRepository<Kind>& repository, Statistics& statistics)
{
    statistics.set_num_registered_states(repository.template size<UnextendedState<Kind>>());
    statistics.set_state_storage_memory_usage(repository.memory_usage());
}

inline void snapshot_task_repository_statistics(const formalism::Repository& repository, Statistics& statistics)
{
    statistics.set_action_bindings_memory_usage(repository.memory_usage<ygg::Row<formalism::ActionVariant<LiftedTag>>>());
    statistics.set_predicate_bindings_memory_usage(repository.memory_usage<ygg::Row<formalism::Predicate<formalism::StaticTag>>>()
                                                   + repository.memory_usage<ygg::Row<formalism::Predicate<formalism::FluentTag>>>()
                                                   + repository.memory_usage<ygg::Row<formalism::Predicate<formalism::DerivedTag>>>());
    statistics.set_axiom_bindings_memory_usage(repository.memory_usage<ygg::Row<formalism::Axiom<LiftedTag>>>());
    statistics.set_function_bindings_memory_usage(repository.memory_usage<ygg::Row<formalism::Function<formalism::StaticTag>>>()
                                                  + repository.memory_usage<ygg::Row<formalism::Function<formalism::FluentTag>>>()
                                                  + repository.memory_usage<ygg::Row<formalism::Function<formalism::TotalCostTag>>>());
}

}

#endif
