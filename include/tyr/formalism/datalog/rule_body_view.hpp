// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_RULE_BODY_VIEW_HPP_
#define TYR_FORMALISM_DATALOG_RULE_BODY_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/rule_body_data.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <fmt/base.h>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::RuleBody<::tyr::GroundTag>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto static_literals() const noexcept { return self().template member<&urd::record_of<V>::static_literals>(); }

    auto fluent_literals() const noexcept { return self().template member<&urd::record_of<V>::fluent_literals>(); }

    auto derived_literals() const noexcept { return self().template member<&urd::record_of<V>::derived_literals>(); }

    auto numeric_constraints() const noexcept { return self().template member<&urd::record_of<V>::numeric_constraints>(); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind F>
    auto literals() const noexcept
    { return self().template member<::tyr::formalism::rule_body_literals_of<urd::record_of<V>, F>>(); }

    static constexpr auto functions() noexcept { return urd::Functions<> {}; }
};
}  // namespace urd

/// A ground rule's body: its literals and constraints, separated by commas.
template<>
struct fmt::formatter<urd::index_view<tyr::formalism::RuleBody<tyr::GroundTag>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::RuleBody<tyr::GroundTag>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
