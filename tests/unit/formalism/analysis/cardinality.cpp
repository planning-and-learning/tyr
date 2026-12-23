// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "formalism/analysis/cardinality.hpp"

#include <functional>
#include <gtest/gtest.h>
#include <ranges>
#include <vector>
#include <yggdrasil/formalism/scratch_relation.hpp>
#include <yggdrasil/formalism/values.hpp>

namespace tyr::tests
{
namespace
{
namespace relational = formalism::relational;
using relational::Label;
using relational::Relation;
using Columns = formalism::analysis::detail::Columns;

constexpr auto x = Label(0);
constexpr auto y = Label(1);
constexpr auto z = Label(2);

class TyrFormalismCardinality : public testing::Test
{
protected:
    Relation relation(const Columns& columns, const std::vector<std::vector<ygg::Value>>& rows)
    {
        auto result = relational::create(columns, std::views::empty<ygg::PackedRow<ygg::Schema>>, m_scratch);
        for (const auto& row : rows)
            result->insert(row);
        return result;
    }

    // move(from, to, direction) on a cycle of three cells: a cell and a direction have a single successor.
    Relation cycle() { return relation({ x, y, z }, { { 0, 1, 7 }, { 1, 2, 7 }, { 2, 0, 7 }, { 1, 0, 8 }, { 2, 1, 8 }, { 0, 2, 8 } }); }

    size_t num_projected(const Relation& relation, const Columns& columns) { return relational::size(relational::project(relation, columns, m_scratch)); }

    double estimate(const Columns& columns, const std::vector<std::reference_wrapper<const Relation>>& relations)
    { return formalism::analysis::detail::estimate_cardinality(columns, relations, 100, m_scratch); }

    ygg::FreeScratchRelations& scratch() { return m_scratch; }

private:
    ygg::FreeScratchRelations m_scratch;
};

TEST_F(TyrFormalismCardinality, ProjectsToDistinctTuples)
{
    EXPECT_EQ(num_projected(cycle(), { x }), 3);
    EXPECT_EQ(num_projected(cycle(), { z }), 2);
    EXPECT_EQ(num_projected(cycle(), { x, z }), 6);
    EXPECT_EQ(num_projected(cycle(), {}), 1);
    EXPECT_EQ(num_projected(relation({ x }, {}), {}), 0);
}

TEST_F(TyrFormalismCardinality, SelectsEqualColumnsAndValues)
{
    const auto input = relation({ x, y }, { { 0, 0 }, { 0, 1 }, { 1, 1 } });
    EXPECT_EQ(relational::size(relational::select_equal_columns(input, x, y, scratch())), 2);
    EXPECT_EQ(relational::size(relational::select_equal_value(input, y, urd::index<formalism::Object>(0), scratch())), 1);
}

TEST_F(TyrFormalismCardinality, IsExactForASingleRelation)
{
    const auto single = cycle();
    EXPECT_DOUBLE_EQ(estimate({ x, y, z }, { single }), 6);
}

TEST_F(TyrFormalismCardinality, IsTheProductWithoutRelations)
{
    EXPECT_DOUBLE_EQ(estimate({ x, z }, {}), 10'000);
    EXPECT_DOUBLE_EQ(estimate({}, {}), 1);
}

TEST_F(TyrFormalismCardinality, TakesTheSmallestDegree)
{
    // The first relation leaves two objects for x, and the second one leaves one.
    const auto first = relation({ x }, { { 0 }, { 1 } });
    const auto second = relation({ x, y }, { { 0, 5 }, { 0, 6 } });
    EXPECT_DOUBLE_EQ(estimate({ x, y }, { first, second }), 2);
}

TEST_F(TyrFormalismCardinality, UsesAverageDegrees)
{
    // Over the first relation, y = 0 leaves three objects for x, and y = 1, 2 and 3 leave one: 6 / 4 on average.
    const auto first = relation({ x, y }, { { 0, 1 }, { 0, 2 }, { 0, 3 }, { 1, 0 }, { 2, 0 }, { 3, 0 } });
    // The second relation leaves y = 0 only, and two objects for z.
    const auto second = relation({ y, z }, { { 0, 5 }, { 0, 6 } });
    EXPECT_DOUBLE_EQ(estimate({ x, y, z }, { first, second }), 1 * 1.5 * 2);
}
}
}
