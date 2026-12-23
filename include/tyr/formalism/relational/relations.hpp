// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_RELATIONAL_RELATIONS_HPP_
#define TYR_FORMALISM_RELATIONAL_RELATIONS_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/relational/operations.hpp"
#include "tyr/formalism/relational/plan_construction.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <urd/elements/handle.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/formalism/column_layout.hpp>
#include <yggdrasil/formalism/scratch_relation.hpp>
#include <yggdrasil/formalism/values.hpp>

/// The operations as functions from relations to a relation drawn from scratch.
namespace tyr::formalism::relational
{
using Relation = urd::handle<ygg::FreeScratchRelation>;
using Label = urd::index<ygg::Column>;

inline auto labels(const Relation& relation) { return relation->view().columns() | std::views::transform(&ygg::ColumnLayout::label); }

inline bool has_label(const Relation& relation, Label label)
{
    return std::ranges::any_of(labels(relation), [&](const auto other) { return other == label; });
}

inline size_t size(const Relation& relation) { return std::ranges::size(relation->view().rows()); }

/// All values of the relation, row by row.
inline urd::Store<urd::sequence<ygg::uint_t>> values(const Relation& relation)
{
    auto result = urd::Store<urd::sequence<ygg::uint_t>> {};
    for (const auto& row : relation->view().rows())
        ygg::with_values(row,
                         [&](const auto& objects)
                         { std::ranges::transform(objects, std::back_inserter(result), [](const auto value) { return static_cast<ygg::uint_t>(value); }); });
    return result;
}

/// The rows of objects, with a label for each column.
template<std::ranges::input_range Labels, std::ranges::input_range Rows>
Relation create(const Labels& labels, Rows&& rows, ygg::FreeScratchRelations& scratch)
{
    auto columns = urd::Store<urd::sequence<ygg::ColumnLayout>> {};
    for (const auto label : labels)
        columns.emplace_back(label, ygg::type_id<urd::index<Object>>);
    auto result = scratch.draw(columns);
    for (const auto row : rows)
        ygg::with_values(row, [&](const auto& values) { result->insert(values); });
    return result;
}

template<std::ranges::input_range Labels>
Relation project(const Relation& relation, const Labels& labels, ygg::FreeScratchRelations& scratch)
{
    const auto plan = make_projection_plan(relation->view().columns(), urd::Store<urd::sequence<Label>>(std::ranges::begin(labels), std::ranges::end(labels)));
    auto result = scratch.draw(plan.output_columns);
    auto workspace = Workspace {};
    project(relation->view(), plan, *result, workspace);
    return result;
}

inline Relation join(const Relation& left, const Relation& right, ygg::FreeScratchRelations& scratch)
{
    const auto plan = make_join_plan(left->view().columns(), right->view().columns());
    auto result = scratch.draw(plan.output_columns);
    auto workspace = Workspace {};
    join(left->view(), right->view(), plan, *result, workspace);
    return result;
}

inline Relation select_equal_columns(const Relation& relation, Label left, Label right, ygg::FreeScratchRelations& scratch)
{
    auto result = scratch.draw(relation->view().columns());
    select_equal_columns(relation->view(), make_select_equal_plan(relation->view().columns(), left, right), *result);
    return result;
}

inline Relation select_equal_value(const Relation& relation, Label label, urd::index<Object> object, ygg::FreeScratchRelations& scratch)
{
    auto result = scratch.draw(relation->view().columns());
    const auto plan = make_select_value_plan(relation->view().columns(), label, ygg::type_id<urd::index<Object>>, ygg::encode_value(object));
    select_equal_value(relation->view(), plan, *result);
    return result;
}
}

#endif
