// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_RULE_COST_VIEW_HPP_
#define TYR_FORMALISM_DATALOG_RULE_COST_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/rule_cost_data.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_view.hpp"

#include <fmt/base.h>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, typename V>
struct view_mixin<::tyr::formalism::RuleCost<T>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto constant() const noexcept { return self().template member<&urd::record_of<V>::constant>(); }

    auto terms() const noexcept { return self().template member<&urd::record_of<V>::terms>(); }

    static constexpr auto functions() noexcept { return urd::Functions<> {}; }
};
}  // namespace urd

/// The edge cost of a rule: its constant, then its terms, joined by +.
template<tyr::TaskKind T>
struct fmt::formatter<urd::index_view<tyr::formalism::RuleCost<T>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::RuleCost<T>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
