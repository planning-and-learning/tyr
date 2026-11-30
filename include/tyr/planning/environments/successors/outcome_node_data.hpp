// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_DATA_HPP_
#define TYR_PLANNING_ENVIRONMENTS_SUCCESSORS_OUTCOME_NODE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_data.hpp"

#include <type_traits>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace urd
{
/// One outcome of a transition in an environment whose outcomes carry probabilities (the probabilistic one, and the
/// general one): its node (its successor state and metric), its probability in its distribution, and whether it fails
/// (a running durative action's over-all condition does not hold in it: a plan reaching it is invalid). Stored in the
/// state repository, each once; its node there too (its index).
template<::tyr::planning::ChanceEnvironment E, ::tyr::TaskKind Kind>
struct data<::tyr::planning::OutcomeNode<E, Kind>>
{
    urd::key<::tyr::planning::OutcomeNode<E, Kind>> index;
    urd::index<::tyr::planning::Node<Kind>> node;
    ygg::float_t probability = 1;
    bool failed = false;
    /// What reaching it earns (PPDDL): the change of the task's (reward) from the state it follows (0 without one).
    ygg::float_t reward = 0;

    data() = default;

    data(urd::index<::tyr::planning::Node<Kind>> node_, ygg::float_t probability_, bool failed_, ygg::float_t reward_ = 0) :
        index(),
        node(node_),
        probability(probability_),
        failed(failed_),
        reward(reward_)
    {
    }

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"node", &data::node>,
                           urd::field<"probability", &data::probability>,
                           urd::field<"failed", &data::failed>,
                           urd::field<"reward", &data::reward>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::OutcomeNode<E, Kind>> key() const noexcept { return index; }
};
}

#endif
