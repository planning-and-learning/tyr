// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_MONITORS_COMPILATION_HPP_
#define TYR_FORMALISM_PLANNING_MONITORS_COMPILATION_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/monitor_view.hpp"

#include <span>
#include <urd/elements/index.hpp>

namespace tyr::formalism::monitor
{
/// The monitors of a task's formulas over the state trajectory (a lifted task's domain's and its own constraints, a
/// ground task's ground ones), interned into `repository` (the task's, or a descendant of it), in the order their formulas
/// occur: one per conjunct of them under universal quantifiers only, its leading quantifiers its prefix, its leading
/// preference its occurrence. A slot of its prefix that no state formula of it reads is removed (it does not change its
/// value: its object is put in nowhere it is read), one outside its preference multiplying its occurrences by the
/// objects; equal monitors are one, their occurrences summed.
template<TaskKind T>
MonitorViewList<T> compile_monitors(TaskView<T> task, Repository& repository);

/// The monitors of the formulas `constraints` as compile_monitors(task) makes them, after `width` free variables (an
/// action's parameters for its precondition preferences; their prefixes' slots after them), their quantifiers ranging
/// over `objects` (a task's constants and objects), interned into `repository` with `builder`'s records.
template<TaskKind T>
MonitorViewList<T> compile_monitors(std::span<const ConstraintView<T>> constraints,
                                    ygg::uint_t width,
                                    std::span<const urd::index<Object>> objects,
                                    Builder& builder,
                                    Repository& repository);
}

#endif
