// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/module.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/python/serialization.hpp>

namespace tyr::planning
{

/// The serialization hooks of a task kind's node views, once they are bound.
template<TaskKind Kind>
void bind_node_serialization()
{ ygg::python::bind_serialization(boost::mp11::mp_list<NodeView<Kind>, NodeBuilderView<Kind>, NodeRecordView<Kind>, OwnedNodeRecordView<Kind>> {}); }

template void bind_node_serialization<GroundTag>();
template void bind_node_serialization<LiftedTag>();

}  // namespace tyr::planning
