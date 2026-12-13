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
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto time() const noexcept { return self().template member<&urd::record_of<V>::time>(); }

    auto add_facts() const noexcept { return self().template member<&urd::record_of<V>::add_facts>(); }

    auto del_facts() const noexcept { return self().template member<&urd::record_of<V>::del_facts>(); }
};
}  // namespace urd

#endif
