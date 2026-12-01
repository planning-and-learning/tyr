// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INTERVAL_CONSTRAINT_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_INTERVAL_CONSTRAINT_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/interval_constraint_data.hpp"

#include <fmt/base.h>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, ::tyr::formalism::IntervalConstraintOperator O, typename V>
struct view_mixin<::tyr::formalism::IntervalConstraint<T, O>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto lower() const noexcept { return self().template member<&urd::record_of<V>::lower>(); }

    auto upper() const noexcept { return self().template member<&urd::record_of<V>::upper>(); }

    auto operand() const noexcept { return self().template member<&urd::record_of<V>::operand>(); }
};
}  // namespace urd

/// As PDDL writes it.
template<tyr::TaskKind T, tyr::formalism::IntervalConstraintOperator O>
struct fmt::formatter<urd::index_view<tyr::formalism::IntervalConstraint<T, O>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::IntervalConstraint<T, O>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
