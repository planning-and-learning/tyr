// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ACTION_INDEX_HPP_
#define TYR_FORMALISM_PLANNING_ACTION_INDEX_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <urd/elements/index.hpp>

namespace tyr::formalism
{
template<TaskKind T>
using ActionIndex = urd::index<Action<T>>;
}

#endif
