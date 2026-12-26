// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_FUNCTION_TERM_VIEW_HPP_
#define TYR_FORMALISM_FUNCTION_TERM_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/formatter.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/parameters_view.hpp"

#include <concepts>
#include <fmt/base.h>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::formalism::FactKind F, typename V>
struct view_mixin<::tyr::formalism::FunctionTerm<T, F>, V>
{
    auto parameters() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return member<&record_of<V>::parameters>(*this); }

    auto function() const noexcept
    {
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
        {
            return row().relation();
        }
        else
        {
            return member<&record_of<V>::function>(*this);
        }
    }

    auto terms() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return member<&record_of<V>::terms>(*this); }

    auto row() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return member<&record_of<V>::row>(*this); }

    /// Its objects, by the function's parameters.
    auto objects() const
        requires std::same_as<T, ::tyr::GroundTag>
    { return row().objects(); }

    static constexpr auto functions() noexcept
    {
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
            return urd::Functions<urd::function<"function", &view_mixin::function>, urd::function<"objects", &view_mixin::objects>> {};
        else
            return urd::Functions<> {};
    }
};
}  // namespace urd

/// A function term: (function terms...).
template<tyr::TaskKind T, tyr::formalism::FactKind F>
struct fmt::formatter<urd::index_view<tyr::formalism::FunctionTerm<T, F>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::FunctionTerm<T, F>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
