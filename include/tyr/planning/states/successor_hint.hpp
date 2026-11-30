// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_SUCCESSOR_HINT_HPP_
#define TYR_PLANNING_STATES_SUCCESSOR_HINT_HPP_

#include "tyr/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/state_delta.hpp"

#include <concepts>
#include <optional>
#include <urd/elements/builder.hpp>
#include <urd/elements/index.hpp>

namespace tyr::planning
{

/// A successor state's parent and its exact changes from it: a hint to the state repository's find and insert, by which
/// each pool of a state's storages looks the successor's up and stores it as a difference to the parent's, where it can
/// (urd's find_built and insert_built with hints). The parent is registered in the same storage (of).
template<TaskKind Kind>
struct SuccessorHint
{
    /// The parent's record: its storages' keys.
    const urd::data<State<Kind>>* parent;
    /// The parent's builder (the one its view reads, which outlives a view converted for the hint): its derived atoms,
    /// which a successor's are compared with.
    const urd::builder<State<Kind>, StateRepository<Kind>>* parent_state;
    /// The exact changes from the parent: its fluent facts' and numeric values'.
    const StateDelta* delta;

    /// The hint of a successor of `parent` by `delta`, looked up or registered in `repository`, where a delta applies:
    /// each pool reuses the parent's unchanged subtrees by their node indices, so the parent is registered and its trees
    /// live in the repository's storage. Else none: a parent from other storage would need its subtrees inserted there
    /// first, which is a full insert. A caller passes the hint it gets to the repository's find and insert of the
    /// successor's state (ygg's KeyedRepository: find(state, builders(), hint)), none where it gets none.
    [[nodiscard]] static std::optional<SuccessorHint>
    of(const StateBuilderView<Kind>& parent, const StateDelta& delta, const StateRepository<Kind>& repository);

    /// The parent's key of its storage S.
    template<typename S>
    [[nodiscard]] urd::key<S> parent_key() const noexcept
    {
        if constexpr (std::same_as<S, FactStorage<Kind>>)
            return parent->fact_storage;
        else if constexpr (std::same_as<S, AtomStorage<Kind>>)
            return parent->atom_storage;
        else if constexpr (std::same_as<S, NumericStorage<Kind>>)
            return parent->numeric_storage;
        else if constexpr (std::same_as<S, TemporalStorage<Kind>>)
            return parent->temporal_storage;
        else
        {
            static_assert(std::same_as<S, MonitorStorage<Kind>>, "SuccessorHint::parent_key: a state's storage");
            return parent->monitor_storage;
        }
    }
};

extern template struct SuccessorHint<GroundTag>;
extern template struct SuccessorHint<LiftedTag>;

}

#endif
