// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_FORMALISM_ANALYSIS_CARDINALITY_HPP_
#define TYR_SRC_FORMALISM_ANALYSIS_CARDINALITY_HPP_

#include "tyr/formalism/relational/relations.hpp"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <ranges>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/formalism/scratch_relation.hpp>

/// An estimate of the number of rows in the join of relations from average degrees, without computing the join.
///
/// Once the columns Y of a relation l are bound, l leaves for its column x on average d(x | l, Y) = |l projected to Y + {x}| / |l projected to Y| values. The
/// estimate binds the columns one by one, always the one with the fewest values left, and multiplies these numbers. It is exact for a single relation, and
/// neither an upper nor a lower bound in general: the averages are over the rows of one relation, not over those of the join.
namespace tyr::formalism::analysis::detail
{
using Columns = urd::Store<urd::set<relational::Label>, urd::dense, urd::canonical>;

/// d(x | relation, Y), for the columns Y of the relation that are bound.
inline double degree(relational::Label x, const relational::Relation& relation, const Columns& bound, ygg::FreeScratchRelations& scratch)
{
    auto Y = Columns {};
    std::ranges::copy_if(relational::labels(relation), std::inserter(Y, Y.end()), [&](const auto label) { return bound.contains(label); });
    const auto num_bindings = relational::size(relational::project(relation, Y, scratch));
    Y.insert(x);
    return static_cast<double>(relational::size(relational::project(relation, Y, scratch))) / static_cast<double>(std::max(num_bindings, size_t { 1 }));
}

/// The estimate for the join of the relations over the columns, which include those of the relations. A column has at most num_objects values.
template<std::ranges::forward_range Relations>
double estimate_cardinality(const Columns& columns, const Relations& relations, size_t num_objects, ygg::FreeScratchRelations& scratch)
{
    // The smallest degree so far of each column that is not bound.
    auto num_left = urd::Store<urd::map<relational::Label, double>, urd::sorted> {};
    for (const auto x : columns)
        num_left.emplace(x, static_cast<double>(num_objects));
    auto bound = Columns {};
    const auto update = [&](const relational::Relation& relation)
    {
        for (auto&& [x, number] : num_left)
            if (relational::has_label(relation, x))
                number = std::min(number, degree(x, relation, bound, scratch));
    };

    std::ranges::for_each(relations, update);
    auto result = 1.0;
    while (!num_left.empty())
    {
        const auto [x, number] = *std::ranges::min_element(num_left, {}, [](const auto& entry) { return entry.second; });
        result *= number;
        bound.insert(x);
        num_left.erase(x);
        for (const relational::Relation& relation : relations)
            if (relational::has_label(relation, x))
                update(relation);
    }
    return result;
}
}

#endif
