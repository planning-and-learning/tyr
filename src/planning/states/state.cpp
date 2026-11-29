// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"

template struct urd::builder<::tyr::planning::State<::tyr::GroundTag>, ::tyr::planning::StateRepository<::tyr::GroundTag>>;
template struct urd::builder<::tyr::planning::State<::tyr::LiftedTag>, ::tyr::planning::StateRepository<::tyr::LiftedTag>>;

namespace tyr::planning
{
// The range accessors StateBuilderViewConcept does not ask for (state_view_concepts.hpp), of both state views.
static_assert(::tyr::planning::IterableStateConcept<::tyr::planning::SharedStateBuilderView<::tyr::GroundTag>>);
static_assert(::tyr::planning::IterableViewStateConcept<::tyr::planning::SharedStateBuilderView<::tyr::GroundTag>>);
static_assert(::tyr::planning::IterableStateConcept<::tyr::planning::SharedStateBuilderView<::tyr::LiftedTag>>);
static_assert(::tyr::planning::IterableViewStateConcept<::tyr::planning::SharedStateBuilderView<::tyr::LiftedTag>>);
static_assert(::tyr::planning::IterableStateConcept<::tyr::planning::StateBuilderView<::tyr::GroundTag>>);
static_assert(::tyr::planning::IterableViewStateConcept<::tyr::planning::StateBuilderView<::tyr::GroundTag>>);
static_assert(::tyr::planning::IterableStateConcept<::tyr::planning::StateBuilderView<::tyr::LiftedTag>>);
static_assert(::tyr::planning::IterableViewStateConcept<::tyr::planning::StateBuilderView<::tyr::LiftedTag>>);
}
