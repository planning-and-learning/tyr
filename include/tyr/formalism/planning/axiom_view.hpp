// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_AXIOM_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_AXIOM_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/formatter.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <concepts>
#include <cstddef>
#include <fmt/base.h>
#include <ranges>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formalism/values.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, typename V>
struct view_mixin<::tyr::formalism::Axiom<T>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto variables() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    { return self().template member<&urd::record_of<V>::variables>(); }

    auto row() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return self().template member<&urd::record_of<V>::row>(); }

    auto body() const noexcept { return self().template member<&urd::record_of<V>::body>(); }

    auto head() const noexcept { return self().template member<&urd::record_of<V>::head>(); }

    /// Its rows' column types (a key of row pools): one object column per argument, computed.
    [[nodiscard]] ygg::UniformColumnTypes column_types() const
        requires std::same_as<T, ::tyr::LiftedTag>
    {
        return ygg::uniform_column_types<urd::index<::tyr::formalism::Object>>(
            urd::visit_view(body(), [](const auto& body) { return static_cast<std::size_t>(body.arity()); }));
    }

    auto axiom() const noexcept
        requires std::same_as<T, ::tyr::GroundTag>
    { return row().relation(); }

    static constexpr auto functions() noexcept
    {
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
            return urd::Functions<urd::function<"axiom", &view_mixin::axiom>> {};
        else
            return urd::Functions<urd::function<"column_types", &view_mixin::column_types>> {};
    }
};
}  // namespace urd

/// An axiom: (:derived (head) condition), the variables not in its head under an exists.
template<tyr::TaskKind T>
struct fmt::formatter<urd::index_view<tyr::formalism::Axiom<T>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Axiom<T>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
