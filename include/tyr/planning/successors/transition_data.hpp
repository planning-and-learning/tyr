// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_TRANSITION_DATA_HPP_
#define TYR_PLANNING_SUCCESSORS_TRANSITION_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"

#include <cstdint>
#include <type_traits>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace urd
{

/// An action applied or started (its action tells which): its action binding.
template<>
struct data<::tyr::planning::ActionTransition>
{
    urd::key<::tyr::planning::ActionTransition> index;
    urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>> binding;

    data() = default;

    explicit data(urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>> binding_) : index(), binding(binding_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"binding", &data::binding>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::ActionTransition> key() const noexcept { return index; }
};

/// An open action ended: its action binding, and its position among its state's open actions (an action binding may run
/// several times at once).
template<>
struct data<::tyr::planning::EndTransition>
{
    urd::key<::tyr::planning::EndTransition> index;
    urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>> binding;
    std::uint32_t open { 0 };

    data() = default;

    data(urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>, ygg::Row<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>> binding_, std::uint32_t open_) : index(), binding(binding_), open(open_) {}

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"binding", &data::binding>, urd::field<"open", &data::open>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::EndTransition> key() const noexcept { return index; }
};

/// The next timed initial literals applied: nothing of its own.
template<>
struct data<::tyr::planning::TimedLiteralTransition>
{
    urd::key<::tyr::planning::TimedLiteralTransition> index;

    data() = default;

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::TimedLiteralTransition> key() const noexcept { return index; }
};

/// The initial state drawn: nothing of its own.
template<>
struct data<::tyr::planning::InitialTransition>
{
    urd::key<::tyr::planning::InitialTransition> index;

    data() = default;

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    static constexpr auto fields() noexcept { return urd::Fields<> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::InitialTransition> key() const noexcept { return index; }
};

/// A transition: the one of its kinds it is (what a successor's label stores).
template<>
struct data<::tyr::planning::TransitionVariant>
{
    urd::key<::tyr::planning::TransitionVariant> index;
    ::tyr::planning::TransitionIndexVariant variant;

    data() = default;

    explicit data(::tyr::planning::TransitionIndexVariant variant_) : index(), variant(std::move(variant_)) {}

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"variant", &data::variant>> {}; }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::planning::TransitionVariant> key() const noexcept { return index; }
};

}

#endif
