// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_RELATIONAL_PLAN_CONSTRUCTION_HPP_
#define TYR_FORMALISM_RELATIONAL_PLAN_CONSTRUCTION_HPP_

#include "tyr/formalism/relational/plan_data.hpp"

#include <cstddef>
#include <span>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

/// The plans made from their inputs' columns, which they validate (make_*), and what is computed from a plan.
namespace tyr::formalism::relational
{
/// Keeps the input's columns `columns` in that order (each an input label, once).
urd::data<ProjectionPlan> make_projection_plan(std::span<const ygg::ColumnLayout> input, std::span<const urd::index<ygg::Column>> columns);

/// Joins inputs of the columns `left` and `right` on their common labels.
urd::data<JoinPlan> make_join_plan(std::span<const ygg::ColumnLayout> left, std::span<const ygg::ColumnLayout> right);

/// Unites or subtracts inputs of the columns `left` and `right`, which are the same.
urd::data<SetPlan> make_set_plan(std::span<const ygg::ColumnLayout> left, std::span<const ygg::ColumnLayout> right);

/// Selects the rows of `input` whose columns `left` and `right` (of the same type) hold equal values.
urd::data<SelectEqualPlan> make_select_equal_plan(std::span<const ygg::ColumnLayout> input, urd::index<ygg::Column> left, urd::index<ygg::Column> right);

/// Selects the rows of `input` whose column `column` holds `value` (canonical, encode_value) of type `type`, the column's.
urd::data<SelectValuePlan> make_select_value_plan(std::span<const ygg::ColumnLayout> input, urd::index<ygg::Column> column, ygg::TypeId type, ygg::Value value);

}  // namespace tyr::formalism::relational

#endif
