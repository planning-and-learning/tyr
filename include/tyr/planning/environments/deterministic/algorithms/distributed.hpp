// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_DISTRIBUTED_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_DISTRIBUTED_HPP_

#include <cstddef>

namespace tyr::planning
{

/// This process's rank among the processes of a distributed search (started by mpiexec), initializing MPI if needed:
/// 0 for a process started alone. Only rank 0 needs to report a distributed search's result.
std::size_t distributed_rank();

/// The number of processes of a distributed search (MPI_COMM_WORLD's size), initializing MPI if needed.
std::size_t distributed_size();

}

#endif
