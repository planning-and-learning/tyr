// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"

template struct urd::builder<::tyr::planning::UnextendedState<::tyr::GroundTag>, ::tyr::planning::StateRepository<::tyr::GroundTag>>;
template struct urd::builder<::tyr::planning::UnextendedState<::tyr::LiftedTag>, ::tyr::planning::StateRepository<::tyr::LiftedTag>>;

namespace tyr::planning
{
// The range accessors UnextendedStateViewConcept does not ask for (state_view_concepts.hpp), of both state views.
static_assert(::tyr::planning::IterableStateConcept<::tyr::planning::SharedUnextendedStateBuilderView<::tyr::GroundTag>>);
static_assert(::tyr::planning::IterableViewStateConcept<::tyr::planning::SharedUnextendedStateBuilderView<::tyr::GroundTag>>);
static_assert(::tyr::planning::IterableStateConcept<::tyr::planning::SharedUnextendedStateBuilderView<::tyr::LiftedTag>>);
static_assert(::tyr::planning::IterableViewStateConcept<::tyr::planning::SharedUnextendedStateBuilderView<::tyr::LiftedTag>>);
static_assert(::tyr::planning::IterableStateConcept<::tyr::planning::UnextendedStateBuilderView<::tyr::GroundTag>>);
static_assert(::tyr::planning::IterableViewStateConcept<::tyr::planning::UnextendedStateBuilderView<::tyr::GroundTag>>);
static_assert(::tyr::planning::IterableStateConcept<::tyr::planning::UnextendedStateBuilderView<::tyr::LiftedTag>>);
static_assert(::tyr::planning::IterableViewStateConcept<::tyr::planning::UnextendedStateBuilderView<::tyr::LiftedTag>>);
}
