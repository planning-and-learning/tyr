// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "formalism/analysis/cardinality.hpp"

#include "tyr/formalism/parameter_position.hpp"

#include <gtest/gtest.h>
#include <initializer_list>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::tests
{
namespace
{
using formalism::ParameterPosition;
using formalism::analysis::detail::CardinalityEstimator;
using formalism::analysis::detail::Relation;
using formalism::analysis::detail::Variables;

constexpr auto x = ParameterPosition(0);
constexpr auto y = ParameterPosition(1);
constexpr auto z = ParameterPosition(2);

Relation relation(Variables variables, std::initializer_list<std::initializer_list<ygg::uint_t>> rows)
{
    auto tuples = Relation::Tuples {};
    for (const auto& row : rows)
        tuples.insert(Relation::Tuple(row.begin(), row.end()));
    return Relation(std::move(variables), std::move(tuples));
}

// move(from, to, direction) on a cycle of three cells: a cell and a direction have a single successor.
Relation cycle() { return relation({ x, y, z }, { { 0, 1, 7 }, { 1, 2, 7 }, { 2, 0, 7 }, { 1, 0, 8 }, { 2, 1, 8 }, { 0, 2, 8 } }); }

TEST(TyrFormalismCardinality, ProjectsToDistinctTuples)
{
    EXPECT_EQ(cycle().project({ x }).tuples().size(), 3);
    EXPECT_EQ(cycle().project({ z }).tuples().size(), 2);
    EXPECT_EQ(cycle().project({ x, z }).tuples().size(), 6);
    EXPECT_EQ(cycle().project({}).tuples().size(), 1);
    EXPECT_EQ(relation({ x }, {}).project({}).tuples().size(), 0);
}

TEST(TyrFormalismCardinality, IsExactForASingleRelation)
{
    const auto relations = std::vector { cycle() };
    EXPECT_DOUBLE_EQ(CardinalityEstimator(3, 100, relations).estimate({ x, y, z }, relations), 6);
}

TEST(TyrFormalismCardinality, IsTheProductWithoutRelations)
{
    const auto none = std::vector<Relation> {};
    EXPECT_DOUBLE_EQ(CardinalityEstimator(3, 100, none).estimate({ x, z }, none), 10'000);
    EXPECT_DOUBLE_EQ(CardinalityEstimator(3, 100, none).estimate({}, none), 1);
}

TEST(TyrFormalismCardinality, RestrictsVariablesByTheGivenRelations)
{
    // x and y are free of each other in the join, but not of what the other relations admit.
    EXPECT_DOUBLE_EQ(CardinalityEstimator(3, 100, std::vector { cycle() }).estimate({ x, y }, std::vector<Relation> {}), 9);
}

TEST(TyrFormalismCardinality, UsesAverageDegrees)
{
    // Over the first relation, y = 0 leaves three objects for x, and y = 1, 2 and 3 leave one: 6 / 4 on average.
    const auto relations = std::vector { relation({ x, y }, { { 0, 1 }, { 0, 2 }, { 0, 3 }, { 1, 0 }, { 2, 0 }, { 3, 0 } }),
                                         relation({ y, z }, { { 0, 5 }, { 0, 6 } }) };
    // The second relation leaves y = 0 only, and two objects for z.
    EXPECT_DOUBLE_EQ(CardinalityEstimator(3, 100, relations).estimate({ x, y, z }, relations), 1 * 1.5 * 2);
}
}
}
