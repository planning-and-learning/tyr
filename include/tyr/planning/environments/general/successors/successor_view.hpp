// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_SUCCESSOR_VIEW_HPP_
#define TYR_PLANNING_ENVIRONMENTS_GENERAL_SUCCESSORS_SUCCESSOR_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/general/successors/distribution_view.hpp"
#include "tyr/planning/environments/general/successors/successor_builder.hpp"
#include "tyr/planning/environments/general/successors/successor_data.hpp"
#include "tyr/planning/successors/transition_view.hpp"

#include <urd/elements/view.hpp>

/// A successor in the general environment: its label and its distributions.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::Successor<::tyr::planning::GeneralTag, Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto label() const noexcept { return self().template member<&urd::record_of<V>::label>(); }

    [[nodiscard]] auto distributions() const noexcept { return self().template member<&urd::record_of<V>::distributions>(); }
};

#endif
