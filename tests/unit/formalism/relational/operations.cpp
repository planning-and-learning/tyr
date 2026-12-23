// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/relational/operations.hpp"

#include "tyr/formalism/relational/plan_construction.hpp"
#include "tyr/formalism/relational/relations.hpp"

#include <array>
#include <cista/serialization.h>
#include <gtest/gtest.h>
#include <initializer_list>
#include <limits>
#include <optional>
#include <random>
#include <ranges>
#include <span>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <urd/elements/clone.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/formalism/canonicalization.hpp>
#include <yggdrasil/formalism/scratch_relation.hpp>

namespace tyr::tests
{
namespace
{
namespace relational = formalism::relational;

using ColumnIndex = urd::index<ygg::Column>;

ygg::FreeScratchRelations& scratch()
{
    static ygg::FreeScratchRelations relations;
    return relations;
}

/// A relation drawn from the tests' scratch relations: what they build, read and pass as an operation's output.
class Relation
{
public:
    Relation() : Relation(std::span<const ygg::ColumnLayout>()) {}

    explicit Relation(std::span<const ygg::ColumnLayout> columns) : m_scratch(scratch().draw(columns)) {}

    // NOLINTNEXTLINE(google-explicit-constructor): passed where an operation takes its output
    operator ygg::FreeScratchRelation&() noexcept { return *m_scratch; }

    // NOLINTNEXTLINE(google-explicit-constructor): read where an operation checks its output against an input
    operator const ygg::FreeScratchRelation&() const noexcept { return *m_scratch; }

    [[nodiscard]] ygg::FreeScratchRelation& get() noexcept { return *m_scratch; }

    [[nodiscard]] ygg::FreeRelationBuilderView view() const { return m_scratch->view(); }

    [[nodiscard]] std::span<const ygg::ColumnLayout> columns() const { return view().columns(); }

    [[nodiscard]] size_t size() const { return view().rows().size(); }

    [[nodiscard]] size_t arity() const { return view().arity(); }

    [[nodiscard]] bool empty() const { return view().rows().empty(); }

    template<ygg::RowValues V>
    [[nodiscard]] bool contains(const V& values) const
    { return view().contains(values); }

    /// The position of the row of these values in tuple order, if it holds one.
    template<ygg::RowValues V>
    [[nodiscard]] std::optional<size_t> find(const V& values) const
    { return view().find(values); }

    /// Its position in tuple order.
    template<ygg::RowValues V>
    size_t insert(const V& values)
    { return m_scratch->insert(values).first; }

    template<ygg::RowValues V>
    bool erase(const V& values)
    { return m_scratch->erase(values); }

    void clear() { m_scratch->clear(); }

    void initialize(std::span<const ygg::ColumnLayout> columns) { m_scratch->initialize(columns); }

    void rename(std::span<const ygg::ColumnLayout> columns) { m_scratch->relation.rename(m_scratch->rows, columns); }

    [[nodiscard]] size_t memory_usage() const { return urd::memory_usage(m_scratch->relation); }

private:
    urd::handle<ygg::FreeScratchRelation> m_scratch;
};

ygg::FreeRelationBuilderView borrow(const Relation& relation) { return relation.view(); }

using Layouts = urd::Store<urd::sequence<ygg::ColumnLayout>>;

/// Columns of type T labeled `labels`.
template<ygg::ColumnValueType T = ygg::uint_t>
Layouts columns_of(std::span<const ColumnIndex> labels)
{
    Layouts columns;
    for (const auto label : labels)
        columns.push_back({ label, ygg::type_id<T> });
    return columns;
}

template<ygg::ColumnValueType T = ygg::uint_t>
Layouts columns_of(std::initializer_list<ColumnIndex> labels)
{ return columns_of<T>(std::span<const ColumnIndex>(labels)); }

/// uint_t columns labeled `labels`.
Layouts cols(std::initializer_list<ColumnIndex> labels) { return columns_of(labels); }

// Each operation with a plan built from its inputs' columns, into a new output of the plan's columns.
template<typename V>
Relation projected(const V& input, std::initializer_list<ColumnIndex> labels)
{
    const auto plan = relational::make_projection_plan(input.columns(), std::span<const ColumnIndex>(labels));
    Relation out(plan.output_columns);
    relational::Workspace workspace;
    relational::project(input, plan, out, workspace);
    return out;
}

template<typename L, typename R>
Relation joined(const L& left_operand, const R& right_operand)
{
    const auto plan = relational::make_join_plan(left_operand.columns(), right_operand.columns());
    Relation out(plan.output_columns);
    relational::Workspace workspace;
    relational::join(left_operand, right_operand, plan, out, workspace);
    return out;
}

template<typename L, typename R>
Relation unioned(const L& left_operand, const R& right_operand)
{
    const auto plan = relational::make_set_plan(left_operand.columns(), right_operand.columns());
    Relation out(plan.output_columns);
    relational::union_(left_operand, right_operand, plan, out);
    return out;
}

template<typename L, typename R>
Relation subtracted(const L& left_operand, const R& right_operand)
{
    const auto plan = relational::make_set_plan(left_operand.columns(), right_operand.columns());
    Relation out(plan.output_columns);
    relational::difference(left_operand, right_operand, plan, out);
    return out;
}

template<typename V, typename Predicate>
Relation selected(const V& input, Predicate predicate)
{
    Relation out(input.columns());
    relational::select(input, predicate, out);
    return out;
}

template<typename T = ygg::uint_t, typename... Args>
auto cells(Args... values)
{ return std::array<ygg::Value, sizeof...(Args)> { ygg::encode_value(T(values))... }; }

template<typename T>
auto packed(std::span<const T> values)
{
    urd::Store<urd::sequence<ygg::Value>> result(values.size());
    for (size_t i = 0; i < values.size(); ++i)
        result[i] = ygg::encode_value(values[i]);
    return result;
}

template<typename T>
auto relocated_serialization(T value)
{
    const auto original = cista::serialize(value);
    auto relocated = original;
    EXPECT_NE(relocated.data(), original.data());
    return relocated;
}

template<typename T = ygg::uint_t>
void expect_relation(const Relation& relation,
                     std::initializer_list<ColumnIndex> columns,
                     std::initializer_list<std::initializer_list<std::type_identity_t<T>>> rows)
{
    urd::Store<urd::sequence<ColumnIndex>> labels;
    for (const auto column : relation.columns())
        labels.push_back(column.label);
    EXPECT_EQ(labels, urd::Store<urd::sequence<ColumnIndex>>(columns));
    ASSERT_EQ(relation.size(), rows.size());
    for (const auto row : rows)
        EXPECT_TRUE(relation.contains(packed(std::span<const T>(row.begin(), row.size()))));
}

urd::Store<urd::set<urd::Store<urd::sequence<ygg::uint_t>>>, urd::sorted> reference_join(const Relation& left_builder, const Relation& right_builder)
{
    const auto left_relation = borrow(left_builder);
    const auto right_relation = borrow(right_builder);
    urd::Store<urd::sequence<std::pair<size_t, size_t>>> keys;
    urd::Store<urd::sequence<size_t>> extra;
    for (size_t right = 0; right < right_relation.columns().size(); ++right)
    {
        bool shared = false;
        for (size_t left = 0; left < left_relation.columns().size(); ++left)
        {
            if (left_relation.columns()[left].label == right_relation.columns()[right].label)
            {
                keys.emplace_back(left, right);
                shared = true;
                break;
            }
        }
        if (!shared)
            extra.push_back(right);
    }
    urd::Store<urd::set<urd::Store<urd::sequence<ygg::uint_t>>>, urd::sorted> result;
    for (size_t left = 0; left < left_relation.rows().size(); ++left)
    {
        for (size_t right = 0; right < right_relation.rows().size(); ++right)
        {
            bool matches = true;
            for (const auto& [l, r] : keys)
                matches = matches
                          && ygg::decode_value<ygg::uint_t>(value_of(left_relation.row(left), l))
                                 == ygg::decode_value<ygg::uint_t>(value_of(right_relation.row(right), r));
            if (!matches)
                continue;
            auto row = urd::Store<urd::sequence<ygg::uint_t>>();
            for (size_t column = 0; column < left_relation.columns().size(); ++column)
                row.push_back(ygg::decode_value<ygg::uint_t>(value_of(left_relation.row(left), column)));
            for (const auto column : extra)
                row.push_back(ygg::decode_value<ygg::uint_t>(value_of(right_relation.row(right), column)));
            result.insert(std::move(row));
        }
    }
    return result;
}

}  // namespace

TEST(TyrFormalismRelational, ProjectionReordersDeduplicatesAndOwnsResults)
{
    Relation relation { cols({ ColumnIndex(1), ColumnIndex(2), ColumnIndex(3) }) };
    relation.insert(cells(7, 8, 1));
    relation.insert(cells(7, 8, 2));
    relation.insert(cells(9, 8, 3));
    auto result = projected(borrow(relation), { ColumnIndex(2), ColumnIndex(1) });
    expect_relation(result, { ColumnIndex(2), ColumnIndex(1) }, { { 8, 7 }, { 8, 9 } });
    const std::array<ColumnIndex, 2> duplicates { ColumnIndex(1), ColumnIndex(1) };
    EXPECT_THROW((relational::make_projection_plan(relation.columns(), duplicates)), std::invalid_argument);
    EXPECT_THROW((relational::make_projection_plan(relation.columns(), std::array { ColumnIndex(4) })), std::out_of_range);
    const auto plan = relational::make_projection_plan(relation.columns(), std::array { ColumnIndex(2), ColumnIndex(1) });
    Relation output(plan.output_columns);
    output.insert(cells(99, 99));
    relational::Workspace workspace;
    relational::project(borrow(relation), plan, output, workspace);
    expect_relation(output, { ColumnIndex(2), ColumnIndex(1) }, { { 8, 7 }, { 8, 9 } });
    relation.clear();
    expect_relation(result, { ColumnIndex(2), ColumnIndex(1) }, { { 8, 7 }, { 8, 9 } });
    relational::project(borrow(relation), plan, output, workspace);
    expect_relation(output, { ColumnIndex(2), ColumnIndex(1) }, {});
}

TEST(TyrFormalismRelational, PlansOwnSchemasAndReuseResolvedPositions)
{
    constexpr auto large = ColumnIndex();
    auto plans = [large]
    {
        auto left = cols({ large, ColumnIndex(1), ColumnIndex(2) });
        auto right = cols({ ColumnIndex(2), ColumnIndex(3), large });
        auto projection = relational::make_projection_plan(left, std::array { ColumnIndex(2), large });
        auto join = relational::make_join_plan(left, right);
        std::ranges::fill(left, ygg::ColumnLayout {});
        std::ranges::fill(right, ygg::ColumnLayout {});
        return std::pair(std::move(projection), std::move(join));
    }();
    auto copied = std::pair(urd::clone(plans.first), urd::clone(plans.second));  // independent of the original
    auto [projection, joining] = std::move(copied);
    Relation left_operand { cols({ large, ColumnIndex(1), ColumnIndex(2) }) };
    Relation right_operand { cols({ ColumnIndex(2), ColumnIndex(3), large }) };
    Relation projected { cols({ ColumnIndex(2), large }) };
    Relation joined { cols({ large, ColumnIndex(1), ColumnIndex(2), ColumnIndex(3) }) };
    relational::Workspace workspace;
    for (ygg::uint_t generation = 0; generation < 3; ++generation)
    {
        left_operand.clear();
        right_operand.clear();
        left_operand.insert(cells(7 + generation, 8, 9));
        left_operand.insert(cells(7 + generation, 10, 9));
        right_operand.insert(cells(9, 11, 7 + generation));
        relational::project(borrow(left_operand), projection, projected, workspace);
        expect_relation(projected, { ColumnIndex(2), large }, { { 9, 7 + generation } });
        relational::join(borrow(left_operand), borrow(right_operand), joining, joined, workspace);
        expect_relation(joined, { large, ColumnIndex(1), ColumnIndex(2), ColumnIndex(3) }, { { 7 + generation, 8, 9, 11 }, { 7 + generation, 10, 9, 11 } });
    }
    const auto guard = relational::make_projection_plan(left_operand.columns(), std::span<const ColumnIndex>());
    Relation exists;
    relational::project(borrow(left_operand), guard, exists, workspace);
    expect_relation(exists, {}, { {} });
    left_operand.clear();
    relational::project(borrow(left_operand), guard, exists, workspace);
    expect_relation(exists, {}, {});
}

TEST(TyrFormalismRelational, PlansSurviveCistaRelocation)
{
    // The owning objects and original byte buffers are gone before decoding.
    auto projection_bytes = relocated_serialization(relational::make_projection_plan(cols({ ColumnIndex(3), ColumnIndex(1), ColumnIndex(2), ColumnIndex(4) }),
                                                                                     std::array { ColumnIndex(4), ColumnIndex(3) }));
    auto join_bytes = relocated_serialization(
        relational::make_join_plan(cols({ ColumnIndex(3), ColumnIndex(1), ColumnIndex(2) }), cols({ ColumnIndex(2), ColumnIndex(4), ColumnIndex(1) })));
    const auto* projection = cista::deserialize<urd::data<relational::ProjectionPlan>>(projection_bytes);
    const auto* joining = cista::deserialize<urd::data<relational::JoinPlan>>(join_bytes);
    const auto values = [](const auto& range)
    {
        urd::Store<urd::sequence<ColumnIndex>> labels;
        for (const auto column : range)
            labels.push_back(column.label);
        return labels;
    };
    const auto offsets = [](const auto& range)
    {
        urd::Store<urd::sequence<size_t>> result;
        for (const auto column : range)
            result.push_back(column.value);
        return result;
    };
    EXPECT_EQ(values(projection->input_columns), (urd::Store<urd::sequence<ColumnIndex>> { ColumnIndex(3), ColumnIndex(1), ColumnIndex(2), ColumnIndex(4) }));
    EXPECT_EQ(values(projection->output_columns), (urd::Store<urd::sequence<ColumnIndex>> { ColumnIndex(4), ColumnIndex(3) }));
    EXPECT_EQ(offsets(projection->positions), (urd::Store<urd::sequence<size_t>> { 3, 0 }));
    EXPECT_EQ(values(joining->left_columns), (urd::Store<urd::sequence<ColumnIndex>> { ColumnIndex(3), ColumnIndex(1), ColumnIndex(2) }));
    EXPECT_EQ(values(joining->right_columns), (urd::Store<urd::sequence<ColumnIndex>> { ColumnIndex(2), ColumnIndex(4), ColumnIndex(1) }));
    EXPECT_EQ(values(joining->output_columns), (urd::Store<urd::sequence<ColumnIndex>> { ColumnIndex(3), ColumnIndex(1), ColumnIndex(2), ColumnIndex(4) }));
    EXPECT_EQ(offsets(joining->left_keys), (urd::Store<urd::sequence<size_t>> { 2, 1 }));
    EXPECT_EQ(offsets(joining->right_keys), (urd::Store<urd::sequence<size_t>> { 0, 2 }));
    EXPECT_EQ(offsets(joining->right_payload), (urd::Store<urd::sequence<size_t>> { 1 }));

    // Keep the relocated buffers unchanged and alive while using decoded plans.
    Relation left_operand(joining->left_columns);
    Relation right_operand(joining->right_columns);
    left_operand.insert(cells(10, 1, 2));
    left_operand.insert(cells(11, 1, 3));
    right_operand.insert(cells(2, 20, 1));
    right_operand.insert(cells(3, 30, 1));
    right_operand.insert(cells(2, 99, 9));
    Relation joined(joining->output_columns);
    Relation projected(projection->output_columns);
    relational::Workspace workspace;
    relational::join(borrow(left_operand), borrow(right_operand), *joining, joined, workspace);
    expect_relation(joined, { ColumnIndex(3), ColumnIndex(1), ColumnIndex(2), ColumnIndex(4) }, { { 10, 1, 2, 20 }, { 11, 1, 3, 30 } });
    relational::project(borrow(joined), *projection, projected, workspace);
    expect_relation(projected, { ColumnIndex(4), ColumnIndex(3) }, { { 20, 10 }, { 30, 11 } });
}

TEST(TyrFormalismRelational, DefaultPlansRoundTripAndEvaluateNullaryRelations)
{
    auto projection_bytes = relocated_serialization(urd::data<relational::ProjectionPlan> {});
    auto join_bytes = relocated_serialization(urd::data<relational::JoinPlan> {});
    const auto* projection = cista::deserialize<urd::data<relational::ProjectionPlan>>(projection_bytes);
    const auto* joining = cista::deserialize<urd::data<relational::JoinPlan>>(join_bytes);
    EXPECT_TRUE(projection->input_columns.empty());
    EXPECT_TRUE(projection->output_columns.empty());
    EXPECT_TRUE(projection->positions.empty());
    EXPECT_TRUE(joining->left_columns.empty());
    EXPECT_TRUE(joining->right_columns.empty());
    EXPECT_TRUE(joining->output_columns.empty());
    EXPECT_TRUE(joining->left_keys.empty());
    EXPECT_TRUE(joining->right_keys.empty());
    EXPECT_TRUE(joining->right_payload.empty());

    Relation left_operand, right_operand, projected, joined;
    relational::Workspace workspace;
    for (const bool left_nonempty : { false, true })
        for (const bool right_nonempty : { false, true })
        {
            left_operand.clear();
            right_operand.clear();
            if (left_nonempty)
                left_operand.insert(cells());
            if (right_nonempty)
                right_operand.insert(cells());
            relational::project(borrow(left_operand), *projection, projected, workspace);
            EXPECT_EQ(projected.columns().size(), 0);
            EXPECT_EQ(projected.size(), left_nonempty ? 1 : 0);
            relational::join(borrow(left_operand), borrow(right_operand), *joining, joined, workspace);
            EXPECT_EQ(joined.columns().size(), 0);
            EXPECT_EQ(joined.size(), left_nonempty && right_nonempty ? 1 : 0);
        }
}

TEST(TyrFormalismRelational, PlansValidateSchemasAndOperationsRejectAliasedOutputs)
{
    Relation left { cols({ ColumnIndex(1), ColumnIndex(2) }) };
    left.insert(cells(7, 8));
    relational::Workspace workspace;

    // An output that is an input is rejected before it is cleared.
    const auto identity = relational::make_projection_plan(left.columns(), std::array { ColumnIndex(1), ColumnIndex(2) });
    const auto same = relational::make_join_plan(left.columns(), left.columns());
    EXPECT_THROW(relational::project(borrow(left), identity, left, workspace), std::invalid_argument);
    EXPECT_THROW(relational::join(borrow(left), borrow(left), same, left, workspace), std::invalid_argument);
    EXPECT_THROW(relational::semijoin(borrow(left), borrow(left), same, left, workspace), std::invalid_argument);
    EXPECT_THROW(relational::antijoin(borrow(left), borrow(left), same, left, workspace), std::invalid_argument);
    expect_relation(left, { ColumnIndex(1), ColumnIndex(2) }, { { 7, 8 } });

    // Plans validate the columns they are built from.
    const auto duplicates = cols({ ColumnIndex(1), ColumnIndex(1) });
    const std::array<ColumnIndex, 2> duplicate_labels { ColumnIndex(1), ColumnIndex(1) };
    EXPECT_THROW((relational::make_projection_plan(duplicates, std::array { ColumnIndex(1) })), std::invalid_argument);
    EXPECT_THROW((relational::make_projection_plan(left.columns(), duplicate_labels)), std::invalid_argument);
    EXPECT_THROW((relational::make_projection_plan(cols({ ColumnIndex(1) }), std::array { ColumnIndex(2) })), std::out_of_range);
    EXPECT_THROW((relational::make_join_plan(duplicates, cols({ ColumnIndex(2), ColumnIndex(3) }))), std::invalid_argument);
    EXPECT_THROW((relational::make_join_plan(cols({ ColumnIndex(1), ColumnIndex(2) }), duplicates)), std::invalid_argument);
    EXPECT_THROW((relational::make_join_plan(cols({ ColumnIndex(1) }), columns_of<double>({ ColumnIndex(1) }))), std::invalid_argument);
    EXPECT_THROW((relational::make_set_plan(cols({ ColumnIndex(1), ColumnIndex(2) }), cols({ ColumnIndex(2), ColumnIndex(1) }))), std::invalid_argument);
    EXPECT_THROW((relational::make_set_plan(duplicates, duplicates)), std::invalid_argument);
    EXPECT_THROW((relational::make_select_equal_plan(left.columns(), ColumnIndex(1), ColumnIndex(9))), std::out_of_range);
    EXPECT_THROW((relational::make_select_equal_plan(Layouts { { ColumnIndex(1), ygg::type_id<ygg::uint_t> }, { ColumnIndex(2), ygg::type_id<double> } },
                                                     ColumnIndex(1),
                                                     ColumnIndex(2))),
                 std::invalid_argument);
    EXPECT_THROW((relational::make_select_value_plan(left.columns(), ColumnIndex(9), ygg::type_id<ygg::uint_t>, 3)), std::out_of_range);
    EXPECT_THROW((relational::make_select_value_plan(left.columns(), ColumnIndex(1), ygg::type_id<double>, ygg::encode_value(3.0))), std::invalid_argument);
}

TEST(TyrFormalismRelational, SelectionsSupportColumnsConstantsAndPredicates)
{
    Relation relation { cols({ ColumnIndex(1), ColumnIndex(2) }) };
    relation.insert(cells(1, 1));
    relation.insert(cells(1, 2));
    relation.insert(cells(2, 2));
    const auto equal = relational::make_select_equal_plan(relation.columns(), ColumnIndex(1), ColumnIndex(2));
    const auto first_one =
        relational::make_select_value_plan(relation.columns(), ColumnIndex(1), ygg::type_id<ygg::uint_t>, ygg::encode_value(ygg::uint_t { 1 }));
    const auto second_two =
        relational::make_select_value_plan(relation.columns(), ColumnIndex(2), ygg::type_id<ygg::uint_t>, ygg::encode_value(ygg::uint_t { 2 }));
    Relation output { cols({ ColumnIndex(1), ColumnIndex(2) }) };
    output.insert(cells(99, 99));
    relational::select_equal_columns(borrow(relation), equal, output);
    expect_relation(output, { ColumnIndex(1), ColumnIndex(2) }, { { 1, 1 }, { 2, 2 } });
    relational::select_equal_value(borrow(relation), first_one, output);
    expect_relation(output, { ColumnIndex(1), ColumnIndex(2) }, { { 1, 1 }, { 1, 2 } });
    relational::select_equal_value(borrow(relation), second_two, output);
    expect_relation(output, { ColumnIndex(1), ColumnIndex(2) }, { { 1, 2 }, { 2, 2 } });
    const auto less = [](const auto& row) { return ygg::decode_value<ygg::uint_t>(value_of(row, 0)) < ygg::decode_value<ygg::uint_t>(value_of(row, 1)); };
    relational::select(borrow(relation), less, output);
    expect_relation(output, { ColumnIndex(1), ColumnIndex(2) }, { { 1, 2 } });
}

TEST(TyrFormalismRelational, JoinPreservesAllMatchingRowsAndLogicalColumnOrder)
{
    Relation left_operand { cols({ ColumnIndex(3), ColumnIndex(1), ColumnIndex(2) }) };
    Relation right_operand { cols({ ColumnIndex(2), ColumnIndex(4), ColumnIndex(1) }) };
    left_operand.insert(cells(10, 1, 2));
    left_operand.insert(cells(11, 1, 2));
    left_operand.insert(cells(12, 1, 3));
    right_operand.insert(cells(2, 20, 1));
    right_operand.insert(cells(2, 21, 1));
    right_operand.insert(cells(2, 22, 9));
    right_operand.insert(cells(3, 23, 1));
    right_operand.insert(cells(8, 24, 8));
    expect_relation(joined(borrow(left_operand), borrow(right_operand)),
                    { ColumnIndex(3), ColumnIndex(1), ColumnIndex(2), ColumnIndex(4) },
                    { { 10, 1, 2, 20 }, { 10, 1, 2, 21 }, { 11, 1, 2, 20 }, { 11, 1, 2, 21 }, { 12, 1, 3, 23 } });
    expect_relation(joined(borrow(right_operand), borrow(left_operand)),
                    { ColumnIndex(2), ColumnIndex(4), ColumnIndex(1), ColumnIndex(3) },
                    { { 2, 20, 1, 10 }, { 2, 20, 1, 11 }, { 2, 21, 1, 10 }, { 2, 21, 1, 11 }, { 3, 23, 1, 12 } });
    Relation output { cols({ ColumnIndex(3), ColumnIndex(1), ColumnIndex(2), ColumnIndex(4) }) };
    output.insert(cells(99, 99, 99, 99));
    const auto plan = relational::make_join_plan(left_operand.columns(), right_operand.columns());
    relational::Workspace workspace;
    relational::join(borrow(left_operand), borrow(right_operand), plan, output, workspace);
    EXPECT_EQ(output.size(), 5);
    right_operand.clear();
    relational::join(borrow(left_operand), borrow(right_operand), plan, output, workspace);
    expect_relation(output, { ColumnIndex(3), ColumnIndex(1), ColumnIndex(2), ColumnIndex(4) }, {});
}

TEST(TyrFormalismRelational, JoinHandlesCartesianProductsAndAllSharedColumns)
{
    Relation left_operand { cols({ ColumnIndex(1) }) };
    Relation right_operand { cols({ ColumnIndex(2) }) };
    left_operand.insert(cells(3));
    left_operand.insert(cells(4));
    right_operand.insert(cells(5));
    right_operand.insert(cells(6));
    expect_relation(joined(borrow(left_operand), borrow(right_operand)), { ColumnIndex(1), ColumnIndex(2) }, { { 3, 5 }, { 3, 6 }, { 4, 5 }, { 4, 6 } });
    auto pairs = joined(borrow(left_operand), borrow(right_operand));
    Relation reversed { cols({ ColumnIndex(2), ColumnIndex(1) }) };
    reversed.insert(cells(5, 3));
    reversed.insert(cells(8, 3));
    expect_relation(joined(borrow(pairs), borrow(reversed)), { ColumnIndex(1), ColumnIndex(2) }, { { 3, 5 } });
}

TEST(TyrFormalismRelational, SetOperationsRequireAlignedSignatures)
{
    Relation left_operand { cols({ ColumnIndex(1), ColumnIndex(2) }) };
    Relation right_operand { cols({ ColumnIndex(1), ColumnIndex(2) }) };
    left_operand.insert(cells(1, 2));
    left_operand.insert(cells(3, 4));
    right_operand.insert(cells(3, 4));
    right_operand.insert(cells(5, 6));
    expect_relation(unioned(borrow(left_operand), borrow(right_operand)), { ColumnIndex(1), ColumnIndex(2) }, { { 1, 2 }, { 3, 4 }, { 5, 6 } });
    expect_relation(subtracted(borrow(left_operand), borrow(right_operand)), { ColumnIndex(1), ColumnIndex(2) }, { { 1, 2 } });
    expect_relation(subtracted(borrow(left_operand), borrow(left_operand)), { ColumnIndex(1), ColumnIndex(2) }, {});
    Relation output { cols({ ColumnIndex(1), ColumnIndex(2) }) };
    output.insert(cells(99, 99));
    const auto plan = relational::make_set_plan(left_operand.columns(), right_operand.columns());
    relational::union_(borrow(left_operand), borrow(right_operand), plan, output);
    EXPECT_EQ(output.size(), 3);
    relational::difference(borrow(left_operand), borrow(right_operand), plan, output);
    expect_relation(output, { ColumnIndex(1), ColumnIndex(2) }, { { 1, 2 } });
    auto reversed = projected(borrow(right_operand), { ColumnIndex(2), ColumnIndex(1) });
    EXPECT_THROW(unioned(borrow(left_operand), borrow(reversed)), std::invalid_argument);
    EXPECT_THROW(subtracted(borrow(left_operand), borrow(reversed)), std::invalid_argument);
    auto aligned = projected(borrow(reversed), { ColumnIndex(1), ColumnIndex(2) });
    expect_relation(subtracted(borrow(left_operand), borrow(aligned)), { ColumnIndex(1), ColumnIndex(2) }, { { 1, 2 } });
}

TEST(TyrFormalismRelational, NullaryRelationsObeyBooleanLaws)
{
    Relation false_;
    Relation true_;
    EXPECT_EQ(true_.insert(cells()), 0);
    EXPECT_EQ(true_.insert(cells()), 0);
    EXPECT_EQ(true_.size(), 1);
    EXPECT_EQ(true_.columns().size(), 0);
    EXPECT_TRUE(true_.contains(cells()));
    EXPECT_FALSE(false_.contains(cells()));
    expect_relation(joined(borrow(true_), borrow(true_)), {}, { {} });
    expect_relation(joined(borrow(true_), borrow(false_)), {}, {});
    expect_relation(unioned(borrow(true_), borrow(false_)), {}, { {} });
    expect_relation(subtracted(borrow(true_), borrow(false_)), {}, { {} });
    expect_relation(subtracted(borrow(true_), borrow(true_)), {}, {});
    Relation objects { cols({ ColumnIndex(1) }) };
    objects.insert(cells(7));
    expect_relation(joined(borrow(objects), borrow(true_)), { ColumnIndex(1) }, { { 7 } });
    expect_relation(joined(borrow(true_), borrow(objects)), { ColumnIndex(1) }, { { 7 } });
    expect_relation(joined(borrow(false_), borrow(objects)), { ColumnIndex(1) }, {});
    expect_relation(projected(borrow(objects), std::initializer_list<ColumnIndex> {}), {}, { {} });
    const auto nothing = relational::make_projection_plan(objects.columns(), std::span<const ColumnIndex>());
    Relation output;
    relational::Workspace workspace;
    relational::project(borrow(objects), nothing, output, workspace);
    expect_relation(output, {}, { {} });
    objects.clear();
    relational::project(borrow(objects), nothing, output, workspace);
    expect_relation(output, {}, {});
    expect_relation(selected(borrow(true_), [](const auto& row) { return row.values().size() == 0; }), {}, { {} });
    expect_relation(selected(borrow(true_), [](const auto&) { return false; }), {}, {});
}

TEST(TyrFormalismRelational, OutputGuardsPreserveExistingResults)
{
    Relation input { cols({ ColumnIndex(1), ColumnIndex(2) }) };
    input.insert(cells(3, 4));
    const auto keep = [](const auto&) { return true; };
    const auto equal = relational::make_select_equal_plan(input.columns(), ColumnIndex(1), ColumnIndex(2));
    const auto value = relational::make_select_value_plan(input.columns(), ColumnIndex(1), ygg::type_id<ygg::uint_t>, ygg::encode_value(ygg::uint_t { 3 }));
    const auto projection = relational::make_projection_plan(input.columns(), std::array { ColumnIndex(1), ColumnIndex(2) });
    const auto joining = relational::make_join_plan(input.columns(), input.columns());
    const auto sets = relational::make_set_plan(input.columns(), input.columns());
    relational::Workspace workspace;
    EXPECT_THROW(relational::select(borrow(input), keep, input), std::invalid_argument);
    EXPECT_THROW(relational::select_equal_columns(borrow(input), equal, input), std::invalid_argument);
    EXPECT_THROW(relational::select_equal_value(borrow(input), value, input), std::invalid_argument);
    EXPECT_THROW(relational::project(borrow(input), projection, input, workspace), std::invalid_argument);
    EXPECT_THROW(relational::join(borrow(input), borrow(input), joining, input, workspace), std::invalid_argument);
    EXPECT_THROW(relational::union_(borrow(input), borrow(input), sets, input), std::invalid_argument);
    EXPECT_THROW(relational::difference(borrow(input), borrow(input), sets, input), std::invalid_argument);
    Relation right_only { cols({ ColumnIndex(1), ColumnIndex(2) }) };
    right_only.insert(cells(9, 10));
    EXPECT_THROW(relational::join(borrow(input), borrow(right_only), joining, right_only, workspace), std::invalid_argument);
    EXPECT_THROW(relational::union_(borrow(input), borrow(right_only), sets, right_only), std::invalid_argument);
    EXPECT_THROW(relational::difference(borrow(input), borrow(right_only), sets, right_only), std::invalid_argument);
    expect_relation(right_only, { ColumnIndex(1), ColumnIndex(2) }, { { 9, 10 } });
    ygg::FreeRelationRepository repository;
    const auto alias = input.view();
    EXPECT_THROW(relational::select(alias, keep, input), std::invalid_argument);
    expect_relation(input, { ColumnIndex(1), ColumnIndex(2) }, { { 3, 4 } });
}

TEST(TyrFormalismRelational, OperatorsRespectCanonicalEquality)
{
    // Signed zeros are equal values with one canonical encoding.
    const ygg::FreeRelationRepository builders;
    const auto left_columns = columns_of<double>({ ColumnIndex(1), ColumnIndex(2) });
    const auto right_columns = columns_of<double>({ ColumnIndex(1), ColumnIndex(3) });
    auto left_operand = std::optional<Relation>(std::in_place, left_columns);
    auto right_operand = std::optional<Relation>(std::in_place, right_columns);
    left_operand->insert(std::array { ygg::encode_value(0.0), ygg::encode_value(2.0) });
    left_operand->insert(std::array { ygg::encode_value(3.0), ygg::encode_value(4.0) });
    EXPECT_EQ(left_operand->insert(std::array { ygg::encode_value(-0.0), ygg::encode_value(2.0) }), 0);
    right_operand->insert(std::array { ygg::encode_value(-0.0), ygg::encode_value(5.0) });
    right_operand->insert(std::array { ygg::encode_value(6.0), ygg::encode_value(7.0) });
    auto result = joined(borrow(*left_operand), borrow(*right_operand));
    EXPECT_EQ(result.size(), 1);
    EXPECT_TRUE(result.contains(std::array { ygg::encode_value(0.0), ygg::encode_value(2.0), ygg::encode_value(5.0) }));
    const auto plan = relational::make_join_plan(left_operand->columns(), right_operand->columns());
    relational::Workspace workspace;
    relational::join(borrow(*left_operand), borrow(*right_operand), plan, result, workspace);
    EXPECT_EQ(result.size(), 1);
    EXPECT_TRUE(result.contains(std::array { ygg::encode_value(-0.0), ygg::encode_value(2.0), ygg::encode_value(5.0) }));
    const auto zero = relational::make_select_value_plan(left_operand->columns(), ColumnIndex(1), ygg::type_id<double>, ygg::encode_value(-0.0));
    Relation selected(left_operand->columns());
    relational::select_equal_value(borrow(*left_operand), zero, selected);
    EXPECT_EQ(selected.size(), 1);
    EXPECT_TRUE(selected.contains(std::array { ygg::encode_value(0.0), ygg::encode_value(2.0) }));
    Relation pairs(columns_of<double>({ ColumnIndex(1), ColumnIndex(2) }));
    pairs.insert(std::array { ygg::encode_value(0.0), ygg::encode_value(-0.0) });
    pairs.insert(std::array { ygg::encode_value(2.0), ygg::encode_value(3.0) });
    Relation equal(pairs.columns());
    relational::select_equal_columns(borrow(pairs), relational::make_select_equal_plan(pairs.columns(), ColumnIndex(1), ColumnIndex(2)), equal);
    EXPECT_EQ(equal.size(), 1);
    EXPECT_TRUE(equal.contains(std::array { ygg::encode_value(0.0), ygg::encode_value(0.0) }));
}

TEST(TyrFormalismRelational, NaturalJoinMatchesSmallReferenceAcrossSchemas)
{
    const ygg::FreeRelationRepository builders;
    using SchemaPair = std::pair<urd::Store<urd::sequence<ColumnIndex>>, urd::Store<urd::sequence<ColumnIndex>>>;
    const std::array<SchemaPair, 6> schemas = { {
        { { ColumnIndex(1), ColumnIndex(2), ColumnIndex(3) }, { ColumnIndex(3), ColumnIndex(4), ColumnIndex(1) } },
        { { ColumnIndex(1), ColumnIndex(2) }, { ColumnIndex(2), ColumnIndex(1) } },
        { { ColumnIndex(1) }, { ColumnIndex(2), ColumnIndex(3) } },
        { {}, { ColumnIndex(1) } },
        { { ColumnIndex(1) }, {} },
        { {}, {} },
    } };
    // NOLINTNEXTLINE(bugprone-random-generator-seed): a fixed seed keeps the test reproducible
    std::mt19937 random(1701);
    relational::Workspace workspace;
    for (const auto& [left_columns, right_columns] : schemas)
    {
        const auto join_plan = relational::make_join_plan(columns_of(left_columns), columns_of(right_columns));
        const auto project_plan = relational::make_projection_plan(join_plan.output_columns, left_columns);
        for (size_t trial = 0; trial < 25; ++trial)
        {
            SCOPED_TRACE(trial);
            auto left_operand = std::optional<Relation>(std::in_place, columns_of(left_columns));
            auto right_operand = std::optional<Relation>(std::in_place, columns_of(right_columns));
            for (auto* relation : { &*left_operand, &*right_operand })
            {
                const auto count = random() % 9;
                urd::Store<urd::sequence<ygg::uint_t>> row(relation->columns().size());
                for (size_t i = 0; i < count; ++i)
                {
                    for (auto& value : row)
                        value = random() % 4;
                    relation->insert(packed(std::span<const ygg::uint_t>(row)));
                }
            }
            const auto expected = reference_join(*left_operand, *right_operand);
            Relation result(join_plan.output_columns);
            relational::join(borrow(*left_operand), borrow(*right_operand), join_plan, result, workspace);
            ASSERT_EQ(result.size(), expected.size());
            for (const auto& row : expected)
                EXPECT_TRUE(result.contains(packed(std::span<const ygg::uint_t>(row))));
            Relation projected(columns_of(left_columns));
            relational::project(borrow(result), project_plan, projected, workspace);
            urd::Store<urd::set<urd::Store<urd::sequence<ygg::uint_t>>>, urd::sorted> expected_projection;
            for (const auto& row : expected)
                expected_projection.emplace(row.begin(), row.begin() + static_cast<std::ptrdiff_t>(left_columns.size()));
            ASSERT_EQ(projected.size(), expected_projection.size());
            for (const auto& row : expected_projection)
                EXPECT_TRUE(projected.contains(packed(std::span<const ygg::uint_t>(row))));
            urd::Store<urd::sequence<ColumnIndex>> expected_columns = left_columns;
            for (const auto column : right_columns)
            {
                bool shared = false;
                for (const auto left_column : left_columns)
                    shared = shared || column == left_column;
                if (!shared)
                    expected_columns.push_back(column);
            }
            urd::Store<urd::sequence<ColumnIndex>> actual_columns;
            for (const auto column : result.columns())
                actual_columns.push_back(column.label);
            EXPECT_EQ(actual_columns, expected_columns);
        }
    }
}

template<typename R>
concept CanInsertTypedRow = requires(Relation& relation, const R& row) { relation.insert(row); };

static_assert(CanInsertTypedRow<std::span<const ygg::Value>>);
static_assert(!CanInsertTypedRow<std::span<const ygg::uint_t>>);

template<typename V, typename R>
concept CanQueryTypedRow = requires(const V& view, const R& row) {
    { view.contains(row) } -> std::same_as<bool>;
};

using TypedRelationRepository = ygg::FreeRelationRepository;
using TypedBuilderView = urd::borrowed_view<ygg::Relation<ygg::Schema>, TypedRelationRepository, ygg::FreeRelationBuilder>;
using TypedDataView = urd::borrowed_view<ygg::Relation<ygg::Schema>, TypedRelationRepository>;
using TypedIndexView = urd::index_view<ygg::Relation<ygg::Schema>, TypedRelationRepository>;
static_assert(CanQueryTypedRow<TypedBuilderView, std::span<const ygg::Value>>);
static_assert(CanQueryTypedRow<TypedDataView, std::span<const ygg::Value>>);
static_assert(CanQueryTypedRow<TypedIndexView, std::span<const ygg::Value>>);
static_assert(!CanQueryTypedRow<TypedBuilderView, std::span<const ygg::uint_t>>);
static_assert(!CanQueryTypedRow<TypedDataView, std::span<const ygg::uint_t>>);
static_assert(!CanQueryTypedRow<TypedIndexView, std::span<const ygg::uint_t>>);

}  // namespace tyr::tests
