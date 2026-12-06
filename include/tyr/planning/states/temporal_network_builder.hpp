// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_TEMPORAL_NETWORK_BUILDER_HPP_
#define TYR_PLANNING_STATES_TEMPORAL_NETWORK_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/temporal_network_data.hpp"
#include "tyr/planning/states/temporal_network_row_builder.hpp"
#include "tyr/planning/states/temporal_network_view.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <urd/elements/canonical.hpp>
#include <urd/elements/child.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/pack.hpp>
#include <urd/elements/view.hpp>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// What the rows of a network read through C are drawn from: a builder storage that checks them out (a state
/// repository's builders()), or a pool of their slots (urd::Store<urd::slots<TemporalNetworkRowBuilder>>).
template<typename Pool, typename C>
concept TemporalNetworkRowSource = urd::ChecksOutBuilders<Pool, TemporalNetworkRow, C> || requires(Pool& pool) {
    { pool.make_handle() } -> std::same_as<urd::built_child<TemporalNetworkRow, C>>;
};

}

namespace urd
{

/// A temporal network being built (temporal_network_data.hpp): kept closed under each new constraint, so that
/// consistency, the earliest and latest time of a timepoint and the projection onto a subset of timepoints are reads.
/// Its rows are built and hold a bound into every timepoint while it changes (expand), and are interned (intern) once it
/// is projected: then they are keys, as in a network built from a stored one, so that equal networks are equal readings
/// (urd compares a child by its form). A new row is drawn from the row source its caller passes.
template<typename C>
struct builder<::tyr::planning::TemporalNetwork, C>
{
    using Row = urd::builder<::tyr::planning::TemporalNetworkRow, C>;
    using RowChild = urd::child<::tyr::planning::TemporalNetworkRow, C>;

    /// Its timepoints' rows, by position (the origin first).
    urd::Store<urd::sequence<RowChild>> rows;

    [[nodiscard]] std::size_t timepoints() const noexcept { return rows.size(); }

    /// The row of the timepoint at position `i`: built (expand).
    [[nodiscard]] Row& operator[](std::size_t i) { return urd::built(rows[i]); }

    [[nodiscard]] const Row& operator[](std::size_t i) const { return urd::built(rows[i]); }

    /// Back to the origin alone, its row drawn from `source`. A network is cleared so before it is built (a state
    /// builder's when it is prepared: urd::clear_fields empties it, rows and all).
    template<::tyr::planning::TemporalNetworkRowSource<C> Source>
    void clear(Source& source)
    {
        rows.clear();
        urd::builder_of(rows.emplace_back(), source).bounds.assign(1, ::tyr::formalism::Bound { 0, false });
    }

    /// Every row built: a stored row (its key) built from its record, read through `context`, into a row drawn from
    /// `source` (so that it no longer names a record of `context`: a network moved to another repository).
    template<::tyr::planning::TemporalNetworkRowSource<C> Source>
    void build(const C& context, Source& source)
    {
        for (auto& held : rows)
            if (const auto* key = std::get_if<typename RowChild::key_type>(&held))
            {
                const auto stored = *key;
                urd::build_from(context.view(stored), urd::builder_of(held, source));
            }
    }

    /// Every row built (build) and holding a bound into every timepoint, as its operations need: the bounds a row leaves
    /// out written as they are implied (0 to itself, unbounded into any other timepoint).
    template<::tyr::planning::TemporalNetworkRowSource<C> Source>
    void expand(const C& context, Source& source)
    {
        build(context, source);
        const auto size = timepoints();
        for (std::size_t i = 0; i < size; ++i)
        {
            auto& row = (*this)[i];
            const auto width = row.bounds.size();
            row.bounds.resize(size, ::tyr::formalism::unbounded);
            if (i >= width)
                row[i] = ::tyr::formalism::Bound { 0, false };
        }
    }

    /// A new timepoint, unconstrained but not before the origin (time never runs backwards), its row drawn from
    /// `source`. Its rows expanded.
    template<::tyr::planning::TemporalNetworkRowSource<C> Source>
    ::tyr::planning::Timepoint add_timepoint(Source& source)
    {
        const auto old_size = timepoints();
        for (auto& row : rows)
            urd::built(row).bounds.push_back(::tyr::formalism::unbounded);
        auto& added_row = urd::builder_of(rows.emplace_back(), source);
        added_row.bounds.assign(old_size + 1, ::tyr::formalism::unbounded);
        added_row[old_size] = ::tyr::formalism::Bound { 0, false };
        // t_new >= t_0: t_0 - t_new <= 0. A fresh timepoint keeps the network consistent.
        const auto added = ::tyr::planning::Timepoint(static_cast<std::uint32_t>(old_size));
        static_cast<void>(constrain(added, ::tyr::planning::Timepoint(0), ::tyr::formalism::Bound { 0, false }));
        return added;
    }

    /// Adds t_j - t_i <= bound (< where strict) and closes the network again (O(n^2)); false, with the network unchanged,
    /// if that is inconsistent: a cycle of negative value, or of value 0 with a strict edge. Its rows expanded.
    [[nodiscard]] bool constrain(::tyr::planning::Timepoint i, ::tyr::planning::Timepoint j, ::tyr::formalism::Bound bound)
    {
        auto& self = *this;
        const auto row = std::size_t { i.value };
        const auto column = std::size_t { j.value };
        if (!::tyr::formalism::Bound::tighter(bound, self[row][column]))
            return true;
        // A cycle through the new edge: t_i - t_j <= d(j, i) and t_j - t_i <= bound.
        const auto cycle = self[column][row] + bound;
        const auto slack = ygg::FloatTolerance<ygg::float_t>::tolerance(bound.value, 0);
        if (cycle.value < -slack || (cycle.strict && cycle.value <= slack))
            return false;
        for (std::size_t a = 0; a < timepoints(); ++a)
        {
            auto& row_a = self[a];
            const auto to_i = row_a[row];
            if (to_i.value == ::tyr::formalism::infinity)
                continue;
            for (std::size_t b = 0; b < timepoints(); ++b)
            {
                const auto from_j = self[column][b];
                if (from_j.value == ::tyr::formalism::infinity)
                    continue;
                const auto through = to_i + bound + from_j;
                if (::tyr::formalism::Bound::tighter(through, row_a[b]))
                    row_a[b] = through;
            }
        }
        return true;
    }

    /// Requires lower <= t_j - t_i <= upper (each < where strict; either may be infinite); false, with the network
    /// possibly tightened by the first bound, if inconsistent: callers drop the network then. Its rows expanded.
    [[nodiscard]] bool
    constrain_between(::tyr::planning::Timepoint i, ::tyr::planning::Timepoint j, ::tyr::formalism::Bound lower, ::tyr::formalism::Bound upper)
    {
        return constrain(i, j, upper)
               && (lower.value == -::tyr::formalism::infinity || constrain(j, i, ::tyr::formalism::Bound { -lower.value, lower.strict }));
    }

    /// Constrains it by every finite bound of `other`, the timepoint t of `other` its `timepoint_of[t]`: false if that is
    /// inconsistent (then the bounds that kept it consistent are added). Its rows expanded.
    [[nodiscard]] bool include(const urd::borrowed_view<::tyr::planning::TemporalNetwork, C, builder>& other,
                               std::span<const ::tyr::planning::Timepoint> timepoint_of)
    {
        auto consistent = true;
        for (std::uint32_t i = 0; i < other.timepoints(); ++i)
            for (std::uint32_t j = 0; j < other.timepoints(); ++j)
            {
                const auto bound = other.distance(::tyr::planning::Timepoint(i), ::tyr::planning::Timepoint(j));
                if (i != j && bound.value != ::tyr::formalism::infinity && !constrain(timepoint_of[i], timepoint_of[j], bound))
                    consistent = false;
            }
        return consistent;
    }

    /// Keeps only the timepoints `kept` (the origin first), in that order: the minimal network restricted to them, which
    /// implies exactly what the full one implies about them; of each row only its bounds into the first `anchors` of them
    /// (the origin and the open actions' starts: no future constraint reads the others, as a happening only adds edges out
    /// of an anchor, so every path a future schedule takes through the network ends at one). The rows kept move, through
    /// `kept_rows`, and each gathers its bounds in `gathered` (both the caller's scratch). Its rows expanded.
    void project(std::span<const ::tyr::planning::Timepoint> kept,
                 std::uint32_t anchors,
                 urd::Store<urd::sequence<RowChild>>& kept_rows,
                 urd::Store<urd::sequence<::tyr::formalism::Bound>>& gathered)
    {
        kept_rows.clear();
        for (const auto timepoint : kept)
        {
            auto& row = urd::built(rows[timepoint.value]);
            gathered.clear();
            for (std::uint32_t b = 0; b < anchors; ++b)
                gathered.push_back(row[kept[b].value]);
            row.bounds.assign(gathered.begin(), gathered.end());
            kept_rows.push_back(std::move(rows[timepoint.value]));
        }
        rows.swap(kept_rows);
        kept_rows.clear();  // the dropped rows go back to their pool now, not when the scratch list next is drawn
    }

    /// Every built row interned into `context` (its record scratched from `storage`), held as its key.
    template<typename Storage>
        requires requires(C& context, Row& row, Storage& storage) { context.insert(row, storage); }
    void intern(C& context, Storage& storage)
    {
        for (auto& held : rows)
            if (std::holds_alternative<urd::built_child<::tyr::planning::TemporalNetworkRow, C>>(held))
            {
                const auto key = context.insert(urd::built(held), storage).first.index();
                held.template emplace<typename RowChild::key_type>(key);
            }
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"rows", &builder::rows>> {}; }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"constrain", &builder::constrain, urd::arg<"i">, urd::arg<"j">, urd::arg<"bound">>,
                              urd::function<"constrain_between",
                                            &builder::constrain_between,
                                            urd::arg<"i">,
                                            urd::arg<"j">,
                                            urd::arg<"lower">,
                                            urd::arg<"upper">>> {};
    }
};

}  // namespace urd

#endif
