// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INITIAL_OUTCOME_DATA_HPP_
#define TYR_FORMALISM_PLANNING_INITIAL_OUTCOME_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace urd
{

/// One outcome of a probabilistic initial effect (PPDDL): the effect `choice` it belongs to (its position among the task's
/// probabilistic initial effects; chance picks one outcome of each, independently), its probability, and what it sets in
/// the initial state: fluent literals (added or deleted) and fluent function term values. An effect whose outcomes'
/// probabilities sum below 1 has an outcome setting nothing for the rest.
template<>
struct data<::tyr::formalism::InitialOutcome>
{
    urd::key<::tyr::formalism::InitialOutcome> index;
    ygg::uint_t choice = 0;
    ygg::float_t probability = 1;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> literals;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fterm_values;

    data() = default;

    data(ygg::uint_t choice_,
         ygg::float_t probability_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> literals_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fterm_values_) :
        index(),
        choice(choice_),
        probability(probability_),
        literals(std::move(literals_)),
        fterm_values(std::move(fterm_values_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"choice", &data::choice>,
                           urd::field<"probability", &data::probability>,
                           urd::field<"literals", &data::literals>,
                           urd::field<"fterm_values", &data::fterm_values>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::InitialOutcome> key() const noexcept { return urd::key<::tyr::formalism::InitialOutcome>(index); }
};

}  // namespace urd

#endif
