// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_DATA_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_SUCCESSOR_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_data.hpp"
#include "tyr/planning/environments/successors/outcome_node_data.hpp"
#include "tyr/planning/successors/transition_data.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{
/// A transition from a node where nature picks among its outcomes directly (an adversary in the nondeterministic
/// environment, chance in the probabilistic one): its label and its outcome nodes, each stored in the state repository
/// (their indices). Equal outcomes (same state and metric) are merged; chance's probabilities sum to 1. A transition
/// whose outcomes all fail is not applicable: it has no outcomes.
template<::tyr::planning::OutcomeEnvironment E, ::tyr::TaskKind Kind>
struct data<::tyr::planning::Successor<E, Kind>>
{
    urd::key<::tyr::planning::Successor<E, Kind>> index;
    urd::index<::tyr::planning::TransitionVariant> label;
    urd::flat_vector<urd::index<::tyr::planning::OutcomeNode<E, Kind>>> outcomes;

    data() = default;

    data(urd::index<::tyr::planning::TransitionVariant> label_, urd::flat_vector<urd::index<::tyr::planning::OutcomeNode<E, Kind>>> outcomes_) :
        index(),
        label(label_),
        outcomes(std::move(outcomes_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"label", &data::label>, urd::field<"outcomes", &data::outcomes>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Successor<E, Kind>> key() const noexcept { return index; }
};
}

#endif
