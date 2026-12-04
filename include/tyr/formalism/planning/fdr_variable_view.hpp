// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_FDR_VARIABLE_VIEW_HPP_
#define TYR_FORMALISM_PLANNING_FDR_VARIABLE_VIEW_HPP_

#include "tyr/formalism/declarations.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>

namespace urd
{
template<::tyr::formalism::FactKind T, typename V>
struct view_mixin<::tyr::formalism::FDRVariable<T>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    auto atoms() const noexcept { return self().template member<&urd::record_of<V>::atoms>(); }

    auto domain_size() const noexcept { return atoms().size() + 1; }

    static constexpr auto functions() noexcept { return urd::Functions<urd::function<"domain_size", &view_mixin::domain_size>> {}; }
};
}  // namespace urd

#endif
