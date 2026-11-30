// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_DATA_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"

#include <cstdint>
#include <span>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace urd
{

/// A transition's label: its kind, its action binding (none for timed initial literals), for an end the position of the
/// open action it ends among its state's (an action binding may run several times at once), and its case: the side each
/// condition over a value that depends on a duration not fixed yet takes, in order (TransitionLabel::branch).
template<>
struct data<::tyr::planning::Transition>
{
    urd::key<::tyr::planning::Transition> index;
    ::tyr::planning::TransitionKind kind {};
    urd::flat_optional<urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>> binding;
    std::uint32_t open { 0 };
    urd::flat_vector<std::uint8_t> branch;

    data() = default;

    data(::tyr::planning::TransitionKind kind_,
         const urd::flat_optional<urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>>>& binding_,
         std::uint32_t open_,
         std::span<const std::uint8_t> branch_ = {}) :
        index(),
        kind(kind_),
        binding(binding_),
        open(open_),
        branch()
    {
        for (const auto side : branch_)
            branch.push_back(side);
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"kind", &data::kind>,
                           urd::field<"binding", &data::binding>,
                           urd::field<"open", &data::open>,
                           urd::field<"branch", &data::branch>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::Transition> key() const noexcept { return index; }
};

}

#endif
