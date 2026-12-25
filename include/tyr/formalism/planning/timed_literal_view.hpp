// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_TIMED_LITERAL_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_TIMED_LITERAL_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/timed_literal_data.hpp"

#include <urd/elements/view.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::TimedLiteral, V>
{
    auto time() const noexcept { return member<&record_of<V>::time>(*this); }

    auto add_facts() const noexcept { return member<&record_of<V>::add_facts>(*this); }

    auto del_facts() const noexcept { return member<&record_of<V>::del_facts>(*this); }
};
}  // namespace urd

#endif
