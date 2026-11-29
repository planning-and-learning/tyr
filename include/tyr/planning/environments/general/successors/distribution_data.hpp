// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_DISTRIBUTION_DATA_HPP_
#define TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_DISTRIBUTION_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/successors/outcome_node_data.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <utility>

namespace urd
{
/// One distribution over a transition's outcomes, each with its probability, summing to 1: the general environment
/// lists all of a transition's distributions (only it has them). Stored in the state repository, each once; its outcomes there too (their indices).
template<::tyr::TaskKind Kind>
struct data<::tyr::planning::Distribution<Kind>>
{
    urd::key<::tyr::planning::Distribution<Kind>> index;
    urd::flat_vector<urd::index<::tyr::planning::OutcomeNode<::tyr::planning::GeneralTag, Kind>>> outcomes;

    data() = default;

    explicit data(urd::flat_vector<urd::index<::tyr::planning::OutcomeNode<::tyr::planning::GeneralTag, Kind>>> outcomes_) :
        index(),
        outcomes(std::move(outcomes_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"outcomes", &data::outcomes>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Distribution<Kind>> key() const noexcept { return index; }
};
}

#endif
