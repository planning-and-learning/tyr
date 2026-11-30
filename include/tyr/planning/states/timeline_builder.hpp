// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_
#define TYR_PLANNING_STATES_TIMELINE_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_builder.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/timeline_data.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <cstdint>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>

namespace urd
{

/// A timeline being built (timeline_data.hpp): what the stepper writes a successor's into, read through the state symbol
/// repository, which interns it.
template<typename C>
struct builder<::tyr::planning::Timeline, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::key<::tyr::planning::Timeline> index;
    urd::built_t<urd::flat_vector<::tyr::planning::OpenAction>, C> open;
    urd::built_t<urd::data<::tyr::planning::Frontier>, C> frontier;
    urd::built_t<::tyr::planning::TimedLiteralPosition, C> next_timed_literal;
    urd::built_t<urd::data<::tyr::planning::TemporalNetwork>, C> network;
    urd::built_t<urd::flat_vector<::tyr::planning::DurationVariable>, C> durations;
    urd::built_t<urd::flat_vector<::tyr::planning::FlatSymbolicNode>, C> nodes;
    urd::built_t<urd::flat_vector<::tyr::planning::SymbolicValue>, C> values;
    urd::built_t<urd::flat_vector<::tyr::planning::SymbolicConstraint>, C> constraints;
    urd::built_t<urd::flat_optional<::tyr::planning::SymbolicNodePosition>, C> pending_total_cost;
    urd::built_t<urd::flat_vector<::tyr::planning::EnabledEffect>, C> enabled;
    urd::built_t<urd::flat_vector<urd::index<::tyr::formalism::Object>>, C> enabled_objects;
    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    builder() { clear(); }

    /// Whether it has none of its parts: its network the origin alone, nothing else (a classical state's, and a temporal
    /// one's before anything happened).
    [[nodiscard]] bool empty() const noexcept { return next_timed_literal == ::tyr::planning::TimedLiteralPosition(0) && network.size() <= 1 && open.empty() && frontier.empty() && !extended(); }

    /// Whether it has durations, expressions over them or enabled timed effects (most temporal states have none).
    [[nodiscard]] bool extended() const noexcept
    {
        return !durations.empty() || !nodes.empty() || !values.empty() || !constraints.empty() || pending_total_cost.has_value() || !enabled.empty()
               || !enabled_objects.empty();
    }

    /// Whether a value or a constraint depends on a duration not fixed yet: then the solver checks the state.
    [[nodiscard]] bool symbolic() const noexcept { return !values.empty() || !constraints.empty(); }

    /// Back to the empty timeline; buffers kept.
    void clear()
    {
        index = {};
        open.clear();
        frontier.clear();
        next_timed_literal = ::tyr::planning::TimedLiteralPosition(0);
        network.clear();
        durations.clear();
        nodes.clear();
        values.clear();
        constraints.clear();
        pending_total_cost.reset();
        enabled.clear();
        enabled_objects.clear();
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &builder::open>,
                           urd::field<"frontier", &builder::frontier>,
                           urd::field<"next_timed_literal", &builder::next_timed_literal>,
                           urd::field<"network", &builder::network>,
                           urd::field<"durations", &builder::durations>,
                           urd::field<"nodes", &builder::nodes>,
                           urd::field<"values", &builder::values>,
                           urd::field<"constraints", &builder::constraints>,
                           urd::field<"pending_total_cost", &builder::pending_total_cost>,
                           urd::field<"enabled", &builder::enabled>,
                           urd::field<"enabled_objects", &builder::enabled_objects>> {};
    }
};

/// A state's timeline is built as its builder, held in place by the state's builder as its storages are (a state builder is
/// always unpacked), read through the repository its record is in (urd::record_context: the state symbol repository).
template<typename C>
struct built_form<key<::tyr::planning::Timeline>, C>
{
    using type = builder<::tyr::planning::Timeline, record_context_t<::tyr::planning::Timeline, C>>;
};

}  // namespace urd

#endif
