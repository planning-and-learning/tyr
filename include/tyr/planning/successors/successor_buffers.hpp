// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_SUCCESSOR_BUFFERS_HPP_
#define TYR_PLANNING_SUCCESSORS_SUCCESSOR_BUFFERS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/planning/states/state_delta.hpp"

#include <cstdint>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <vector>
#include <yggdrasil/core/buffers.hpp>
#include <yggdrasil/formalism/row_data.hpp>

namespace tyr::planning
{

/// The buffers a successor generator's worker draws while it writes successors (ygg::Buffers): a successor's changes to
/// its parent (circulated through the successors written, their capacity kept), an action binding's objects (as the
/// monitors count its precondition preferences, as the grounder binds its parameters), an action binding's record (to
/// find the task's interned row by its values).
using SuccessorBuffers = ygg::Buffers<StateDelta,
                                      std::vector<std::uint32_t>,
                                      urd::flat_vector<urd::index<formalism::Object>>,
                                      urd::data<ygg::Row<formalism::ActionVariant<LiftedTag>>>>;

}

#endif
