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

/// The frontier of a state's timeline: the timepoints a new happening is ordered after, by what it reads and writes. Of
/// each state variable (and fluent function term), the run of its entries (VariableEntry, TermEntry): its last writer,
/// the readers since, and the ends that read it over all; the happenings that read every variable apart. What an open
/// action protects over all its open action holds (open_action_data.hpp). A timeline holds it in place
/// (timeline_data.hpp); its builder orders and records happenings (frontier_builder.hpp).
template<>
struct data<::tyr::planning::Frontier>
{
    urd::Store<urd::sequence<::tyr::planning::VariableEntry>, urd::flat> variables;
    urd::Store<urd::sequence<::tyr::planning::TermEntry>, urd::flat> terms;
    /// The happenings that read every variable (a derived condition).
    urd::Store<urd::sequence<::tyr::planning::Timepoint>, urd::flat> every_readers;

    data() = default;

    data(urd::Store<urd::sequence<::tyr::planning::VariableEntry>, urd::flat> variables_,
         urd::Store<urd::sequence<::tyr::planning::TermEntry>, urd::flat> terms_,
         urd::Store<urd::sequence<::tyr::planning::Timepoint>, urd::flat> every_readers_) :
        variables(std::move(variables_)),
        terms(std::move(terms_)),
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
        return urd::Fields<urd::field<"variables", &data::variables, urd::sorted, urd::unique>,
                           urd::field<"terms", &data::terms, urd::sorted, urd::unique>,
                           urd::field<"every_readers", &data::every_readers, urd::sorted, urd::unique>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }
};

}  // namespace urd

#endif
