// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/module.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/state_view.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/python/serialization.hpp>

namespace tyr::planning
{

/// The serialization hooks of a task kind's state views (pyyggdrasil.serialization), once they are bound.
template<TaskKind Kind>
void bind_state_serialization()
{
    ygg::python::bind_serialization(boost::mp11::mp_list<StateView<Kind>,
                                                         StateBuilderView<Kind>,
                                                         StateRecordView<Kind>,
                                                         SharedStateBuilderView<Kind>,
                                                         FactStorageBuilderView<Kind>,
                                                         AtomStorageBuilderView<Kind>,
                                                         NumericStorageBuilderView<Kind>,
                                                         TemporalStorageBuilderView<Kind>,
                                                         MonitorStorageBuilderView<Kind>> {});
}

template void bind_state_serialization<GroundTag>();
template void bind_state_serialization<LiftedTag>();

}  // namespace tyr::planning
