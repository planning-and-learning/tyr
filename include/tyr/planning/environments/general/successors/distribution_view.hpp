// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_DISTRIBUTION_VIEW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_DISTRIBUTION_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/general/successors/distribution_builder.hpp"
#include "tyr/planning/environments/general/successors/distribution_data.hpp"
#include "tyr/planning/environments/successors/outcome_node_view.hpp"

#include <urd/elements/view.hpp>

/// A distribution over outcomes.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::Distribution<Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto outcomes() const noexcept { return self().template member<&urd::record_of<V>::outcomes>(); }
};

#endif
