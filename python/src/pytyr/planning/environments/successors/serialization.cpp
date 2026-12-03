// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/module.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/successors/successor_view.hpp"
#include "tyr/planning/environments/general/successors/distribution_view.hpp"
#include "tyr/planning/environments/general/successors/successor_view.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_view.hpp"
#include "tyr/planning/environments/successors/outcome_node_view.hpp"
#include "tyr/planning/environments/successors/successor_view.hpp"
#include "tyr/planning/states/state_repository.hpp"

#include <boost/mp11.hpp>
#include <concepts>
#include <yggdrasil/python/serialization.hpp>

namespace tyr::planning
{

/// The serialization hooks of a task kind's successor views of environment E and its parts' builder views (where nature
/// acts its outcomes, and in the general environment its distributions; a deterministic one, which plans store, also
/// stored and owned), once they are bound.
template<EnvironmentTag E, TaskKind Kind>
void bind_environment_successor_serialization()
{
    using Repository = StateRepository<Kind>;
    if constexpr (std::same_as<E, DeterministicTag>)
    {
        ygg::python::bind_serialization(
            boost::mp11::mp_list<SuccessorView<E, Kind>, SuccessorBuilderView<E, Kind>, SuccessorRecordView<E, Kind>, OwnedSuccessorRecordView<E, Kind>> {});
    }
    else if constexpr (std::same_as<E, GeneralTag>)
    {
        ygg::python::bind_serialization(boost::mp11::mp_list<SuccessorBuilderView<E, Kind>,
                                                             SuccessorRecordView<E, Kind>,
                                                             urd::borrowed_view<Distribution<Kind>, Repository, urd::builder<Distribution<Kind>, Repository>>,
                                                             urd::borrowed_view<OutcomeNode<E, Kind>, Repository, urd::builder<OutcomeNode<E, Kind>, Repository>>> {});
    }
    else
    {
        using Outcome = urd::borrowed_view<OutcomeNode<E, Kind>, Repository, urd::builder<OutcomeNode<E, Kind>, Repository>>;
        ygg::python::bind_serialization(boost::mp11::mp_list<SuccessorBuilderView<E, Kind>, SuccessorRecordView<E, Kind>, Outcome> {});
    }
}

template void bind_environment_successor_serialization<DeterministicTag, GroundTag>();
template void bind_environment_successor_serialization<DeterministicTag, LiftedTag>();
template void bind_environment_successor_serialization<NondeterministicTag, GroundTag>();
template void bind_environment_successor_serialization<NondeterministicTag, LiftedTag>();
template void bind_environment_successor_serialization<ProbabilisticTag, GroundTag>();
template void bind_environment_successor_serialization<ProbabilisticTag, LiftedTag>();
template void bind_environment_successor_serialization<GeneralTag, GroundTag>();
template void bind_environment_successor_serialization<GeneralTag, LiftedTag>();

}  // namespace tyr::planning
