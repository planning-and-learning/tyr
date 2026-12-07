// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_VARIANT_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_VARIANT_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/formatter.hpp"
#include "tyr/formalism/planning/action_variant_data.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <concepts>
#include <fmt/base.h>
#include <string>
#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <variant>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formalism/values.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>
#include <yggdrasil/serialization/fields.hpp>

namespace urd
{
template<::tyr::TaskKind T, typename V>
struct view_mixin<::tyr::formalism::ActionVariant<T>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    /// The Action<T, E> it is: a view of one of them (std::visit reads it).
    auto variant() const noexcept { return self().template member<&urd::record_of<V>::variant>(); }

    /// Its name: the action's it is (a durative action's: its start's).
    [[nodiscard]] const urd::flat_string& name() const
        requires std::same_as<T, ::tyr::LiftedTag>
    {
        return std::visit(
            [](const auto& action) -> const urd::flat_string&
            {
                return ::tyr::formalism::visit_instantaneous(action, [](const auto& instantaneous) -> const urd::flat_string& { return instantaneous.name(); });
            },
            variant());
    }

    /// Its parameters: those of the action it is.
    auto arity() const noexcept
        requires std::same_as<T, ::tyr::LiftedTag>
    {
        return std::visit([](const auto& action)
                          { return ::tyr::formalism::visit_instantaneous(action, [](const auto& instantaneous) { return instantaneous.arity(); }); },
                          variant());
    }

    /// Its rows' column types (a key of row pools): one object column per parameter, computed.
    [[nodiscard]] ygg::UniformColumnTypes column_types() const
        requires std::same_as<T, ::tyr::LiftedTag>
    { return ygg::uniform_column_types<urd::index<::tyr::formalism::Object>>(arity()); }

    static constexpr auto functions() noexcept
    {
        if constexpr (std::same_as<T, ::tyr::GroundTag>)
            return urd::Functions<> {};
        else
            return urd::Functions<urd::function<"name", &view_mixin::name>,
                                  urd::function<"arity", &view_mixin::arity>,
                                  urd::function<"column_types", &view_mixin::column_types>> {};
    }
};
}  // namespace urd

namespace tyr::formalism
{

/// A lifted action variant serialized by its fields and its name (which its view reads through the action it is: no
/// field of its own), so that a table of actions names them.
template<typename Archive, urd::View V>
    requires urd::HasFields<urd::data<urd::view_kind_t<V>>> && std::same_as<urd::view_kind_t<V>, ActionVariant<LiftedTag>>
void describe_fields(Archive& ar, std::type_identity<V> /*type*/)
{
    ygg::serialization::detail::describe_record<urd::record_of<V>>(ar);
    ar.field("name", [](const V& value) { return std::string(value.name()); });
}

}

/// An action of any environment: as the action it is.
template<tyr::TaskKind T>
struct fmt::formatter<urd::index_view<tyr::formalism::ActionVariant<T>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::ActionVariant<T>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

/// An action's binding held by a view: as a stored one.
template<>
struct fmt::formatter<tyr::formalism::ActionRowBuilderView> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::formalism::ActionRowBuilderView& value, fmt::format_context& context) const;
};

#endif
