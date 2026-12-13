// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_FRONTIER_DATA_HPP_
#define TYR_PLANNING_STATES_FRONTIER_DATA_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <cstdint>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>

namespace urd
{

/// The frontier of a state's timeline: the timepoints a new happening is ordered after, by what it reads and writes. Each
/// state variable's (and fluent function term's) last writer and the readers since; the happenings that read every
/// variable apart. What an open action protects over all its open action holds (open_action_data.hpp). A timeline holds
/// it in place (timeline_data.hpp); its builder orders and records happenings (frontier_builder.hpp).
template<>
struct data<::tyr::planning::Frontier>
{
    urd::Store<urd::sequence<::tyr::planning::VariableEntry>, urd::flat> writers;
    urd::Store<urd::sequence<::tyr::planning::VariableEntry>, urd::flat> readers;
    /// The ends that read a variable over all: an over-all condition holds on the open interval up to its end, so a later
    /// writer of the variable comes no earlier than the end (not epsilon after it).
    urd::Store<urd::sequence<::tyr::planning::VariableEntry>, urd::flat> invariant_ends;
    urd::Store<urd::sequence<::tyr::planning::TermEntry>, urd::flat> numeric_writers;
    urd::Store<urd::sequence<::tyr::planning::TermEntry>, urd::flat> numeric_readers;
    /// The happenings that read every variable (a derived condition).
    urd::Store<urd::sequence<::tyr::planning::Timepoint>, urd::flat> every_readers;

    data() = default;

    data(urd::Store<urd::sequence<::tyr::planning::VariableEntry>, urd::flat> writers_,
         urd::Store<urd::sequence<::tyr::planning::VariableEntry>, urd::flat> readers_,
         urd::Store<urd::sequence<::tyr::planning::VariableEntry>, urd::flat> invariant_ends_,
         urd::Store<urd::sequence<::tyr::planning::TermEntry>, urd::flat> numeric_writers_,
         urd::Store<urd::sequence<::tyr::planning::TermEntry>, urd::flat> numeric_readers_,
         urd::Store<urd::sequence<::tyr::planning::Timepoint>, urd::flat> every_readers_) :
        writers(std::move(writers_)),
        readers(std::move(readers_)),
        invariant_ends(std::move(invariant_ends_)),
        numeric_writers(std::move(numeric_writers_)),
        numeric_readers(std::move(numeric_readers_)),
        every_readers(std::move(every_readers_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"writers", &data::writers, urd::sorted, urd::unique>,
                           urd::field<"readers", &data::readers, urd::sorted, urd::unique>,
                           urd::field<"invariant_ends", &data::invariant_ends, urd::sorted, urd::unique>,
                           urd::field<"numeric_writers", &data::numeric_writers, urd::sorted, urd::unique>,
                           urd::field<"numeric_readers", &data::numeric_readers, urd::sorted, urd::unique>,
                           urd::field<"every_readers", &data::every_readers, urd::sorted, urd::unique>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

}  // namespace urd

#endif
