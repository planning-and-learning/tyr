// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PARAMETERS_VIEW_HPP_
#define TYR_FORMALISM_PARAMETERS_VIEW_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/parameters_data.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>

namespace urd
{
template<typename V>
struct view_mixin<::tyr::formalism::Parameters, V>
{
    auto variables() const noexcept { return member<&record_of<V>::variables>(*this); }
};
}  // namespace urd

#endif
