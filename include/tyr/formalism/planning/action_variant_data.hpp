// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_VARIANT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_VARIANT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <utility>
#include <yggdrasil/formalism/declarations.hpp>

namespace urd
{

/// An action of any environment, interned: the Action<LiftedTag, E> it is. What a domain lists and an action
/// binding binds (ygg::Row<ActionVariant<LiftedTag>>).
template<>
struct data<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>
{
    urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>> index;
    ::tyr::formalism::ActionIndexVariant<::tyr::LiftedTag> variant;

    data() = default;

    data(::tyr::formalism::ActionIndexVariant<::tyr::LiftedTag> variant_) :
        index(),
        variant(std::move(variant_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variant", &data::variant>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&data::variant> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>> key() const noexcept { return urd::key<::tyr::formalism::ActionVariant<::tyr::LiftedTag>>(index); }
};

/// A ground action of any environment, interned: the Action<GroundTag, E> it is. What a ground task lists.
template<>
struct data<::tyr::formalism::ActionVariant<::tyr::GroundTag>>
{
    urd::key<::tyr::formalism::ActionVariant<::tyr::GroundTag>> index;
    ::tyr::formalism::ActionIndexVariant<::tyr::GroundTag> variant;

    data() = default;

    data(::tyr::formalism::ActionIndexVariant<::tyr::GroundTag> variant_) :
        index(),
        variant(std::move(variant_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) noexcept = default;
    data& operator=(data&& other) noexcept = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variant", &data::variant>> {};
    }

    static constexpr auto identifying_members() noexcept
    {
        return urd::Members<&data::variant> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::ActionVariant<::tyr::GroundTag>> key() const noexcept { return urd::key<::tyr::formalism::ActionVariant<::tyr::GroundTag>>(index); }
};
}  // namespace urd

#endif
