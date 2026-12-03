// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "pytyr/planning/module.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/transition_builder.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <boost/mp11.hpp>
#include <yggdrasil/python/serialization.hpp>

namespace tyr::planning
{

/// The serialization hooks of a task kind's label views (a stored transition's, a transition's builder view and record
/// view), once they are bound: alike in every environment.
template<TaskKind Kind>
void bind_successor_serialization()
{
    using Repository = StateRepository<Kind>;
    boost::mp11::mp_for_each<boost::mp11::mp_list<ActionTransition, EndTransition, TimedLiteralTransition, InitialTransition, TransitionVariant>>(
        [&]<typename T>(T)
        {
            ygg::python::bind_serialization(boost::mp11::mp_list<urd::index_view<T, Repository>,
                                                                 urd::borrowed_view<T, Repository, urd::builder<T, Repository>>,
                                                                 urd::borrowed_view<T, Repository>> {});
        });
}

template void bind_successor_serialization<GroundTag>();
template void bind_successor_serialization<LiftedTag>();

}  // namespace tyr::planning
