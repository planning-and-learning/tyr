// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SUCCESSOR_BUFFERS_HPP_
#define TYR_PLANNING_SUCCESSORS_SUCCESSOR_BUFFERS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"

#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/buffers.hpp>
#include <yggdrasil/formalism/row_data.hpp>

namespace tyr::planning
{

/// The buffers a successor generator's worker draws while it writes successors (ygg::Buffers): an action binding's
/// objects (as the grounder binds its parameters), an action binding's record (to find, or intern, the task's row by its
/// values).
using SuccessorBuffers =
    ygg::Buffers<urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat>, urd::data<ygg::Row<formalism::ActionVariant<LiftedTag>>>>;

}

#endif
