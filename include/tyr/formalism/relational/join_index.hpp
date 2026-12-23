// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_RELATIONAL_JOIN_INDEX_HPP_
#define TYR_FORMALISM_RELATIONAL_JOIN_INDEX_HPP_

#include "tyr/formalism/relational/plan_data.hpp"
#include "tyr/formalism/relational/relation_view.hpp"

#include <cstddef>
#include <iterator>
#include <ranges>
#include <span>
#include <urd/elements/hash.hpp>
#include <urd/memory.hpp>
#include <urd/repr/containers/schema_rows.hpp>
#include <urd/repr/maps/postings.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vector>

namespace tyr::formalism::relational::detail
{
/// The value of a row's field: a stored row's (read without decoding the others), or a row of values' (a built row's, a
/// query's frame of variables).
template<ygg::RowValues R>
ygg::Value field_value(const R& values, size_t position) noexcept
{ return *std::ranges::next(std::ranges::begin(values), static_cast<std::ptrdiff_t>(position)); }

/// Hash the key fields' canonical values in logical key order, without materializing a key: as urd::hash_range of them.
template<typename R>
ygg::hash_t join_key_hash(const R& row, std::span<const ColumnSlice> keys) noexcept
{
    return urd::hash_range(keys | std::views::transform([&](const ColumnSlice& key) { return field_value(row, key.value); }));
}

template<typename L, typename R>
bool join_keys_equal(const L& left, std::span<const ColumnSlice> left_keys, const R& right, std::span<const ColumnSlice> right_keys) noexcept
{
    for (size_t i = 0; i < left_keys.size(); ++i)
        if (field_value(left, left_keys[i].value) != field_value(right, right_keys[i].value))
            return false;
    return true;
}

template<ygg::RelationViewConcept<ygg::Schema> V>
void build_join_index(const V& build, std::span<const ColumnSlice> keys, urd::Store<urd::map<ygg::hash_t, size_t>, urd::multi, urd::retains>& index)
{
    index.clear();
    index.reserve(build.rows().size());
    for (size_t i = 0; i < build.rows().size(); ++i)
        index.insert({ urd::visit_view(build.row(i), [&](const auto& row) { return join_key_hash(row.values(), keys); }), i });
}
}  // namespace tyr::formalism::relational::detail

#endif
