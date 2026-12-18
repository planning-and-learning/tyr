// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/repository.hpp"
#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/temporal_network_builder.hpp"
#include "tyr/planning/states/temporal_network_view.hpp"

#include <array>
#include <cstddef>
#include <gtest/gtest.h>
#include <memory>
#include <urd/elements/view.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>

namespace tyr::tests::planning_temporal_network
{
namespace
{
using Network = tyr::planning::TemporalNetworkBuilder;
using tyr::planning::temporal_epsilon;
using tyr::planning::Timepoint;

/// A bound that admits its value, and one that excludes it.
constexpr formalism::Bound at_most(ygg::float_t value) { return formalism::Bound { value, false }; }

constexpr formalism::Bound strictly(ygg::float_t value) { return formalism::Bound { value, true }; }

/// Where the networks' rows are drawn from: created before them, so that it outlives them.
urd::Store<urd::slots<tyr::planning::TemporalNetworkRowBuilder>>& row_pool()
{
    static auto pool = urd::Store<urd::slots<tyr::planning::TemporalNetworkRowBuilder>> {};
    return pool;
}

/// A network of the origin alone.
Network origin()
{
    auto network = Network();
    tyr::planning::clear(network, row_pool());
    return network;
}

/// A network read: through a state symbol repository (it holds no children, so any one's).
auto read(const Network& network)
{
    static const auto symbols = tyr::planning::StateSymbolRepository(std::make_shared<formalism::Repository>());
    return tyr::planning::TemporalNetworkBuilderView(&network, &symbols);
}

/// Durations, release times and orderings propagate to the earliest times; latest times stay unbounded without deadlines.
TEST(TyrTests, TemporalNetworkPropagatesEarliestTimes)
{
    auto network = origin();
    const auto start = tyr::planning::add_timepoint(network, row_pool());
    const auto end = tyr::planning::add_timepoint(network, row_pool());
    ASSERT_TRUE(network.constrain_between(start, end, at_most(2), at_most(5)));  // a duration in [2, 5]
    ASSERT_TRUE(network.constrain(start, Timepoint(0), at_most(-1)));            // the start at time 1 or later
    EXPECT_DOUBLE_EQ(read(network).earliest(start).value, 1);
    EXPECT_DOUBLE_EQ(read(network).earliest(end).value, 3);
    EXPECT_EQ(read(network).latest(end), formalism::unbounded);

    // A happening after the end, separated by epsilon.
    const auto next = tyr::planning::add_timepoint(network, row_pool());
    ASSERT_TRUE(network.constrain(next, end, at_most(-temporal_epsilon)));
    EXPECT_NEAR(read(network).earliest(next).value, 3 + temporal_epsilon, 1e-12);
}

/// A constraint that contradicts the network is rejected and leaves it unchanged.
TEST(TyrTests, TemporalNetworkRejectsInconsistency)
{
    auto network = origin();
    const auto start = tyr::planning::add_timepoint(network, row_pool());
    const auto end = tyr::planning::add_timepoint(network, row_pool());
    ASSERT_TRUE(network.constrain_between(start, end, at_most(2), at_most(5)));
    const auto before = std::array { read(network).distance(start, end), read(network).distance(end, start) };
    EXPECT_FALSE(network.constrain(start, end, at_most(1)));  // shorter than its minimum duration
    EXPECT_EQ(read(network).distance(start, end), before[0]);
    EXPECT_EQ(read(network).distance(end, start), before[1]);
    // A deadline before the earliest end.
    ASSERT_TRUE(network.constrain(start, Timepoint(0), at_most(-1)));
    EXPECT_FALSE(network.constrain(Timepoint(0), end, at_most(2)));
}

/// Projecting out a timepoint keeps what the network implies about the others.
TEST(TyrTests, TemporalNetworkProjectsExactly)
{
    auto network = origin();
    const auto a = tyr::planning::add_timepoint(network, row_pool());
    const auto b = tyr::planning::add_timepoint(network, row_pool());
    const auto c = tyr::planning::add_timepoint(network, row_pool());
    ASSERT_TRUE(network.constrain_between(a, b, at_most(1), at_most(2)));
    ASSERT_TRUE(network.constrain_between(b, c, at_most(3), at_most(4)));
    const auto kept = std::array<Timepoint, 3> { Timepoint(0), a, c };
    auto kept_rows = urd::Store<urd::sequence<urd::child<tyr::planning::TemporalNetworkRow, tyr::planning::StateSymbolRepository>>> {};
    auto gathered = urd::Store<urd::sequence<formalism::Bound>> {};
    tyr::planning::project(network, kept, 3, kept_rows, gathered);  // every timepoint kept an anchor: all bounds stay
    ASSERT_EQ(network.rows.size(), 3);
    // c - a in [4, 6], through the projected-out b.
    EXPECT_DOUBLE_EQ(read(network).distance(Timepoint(1), Timepoint(2)).value, 6);
    EXPECT_DOUBLE_EQ(read(network).distance(Timepoint(2), Timepoint(1)).value, -4);
}

/// Strict bounds: they add strictly, tie-break tighter than non-strict ones, and a cycle of value 0 through a strict edge
/// is inconsistent; a schedule chooses a strictly bounded time epsilon inside.
TEST(TyrTests, TemporalNetworkKeepsStrictBounds)
{
    auto network = origin();
    const auto start = tyr::planning::add_timepoint(network, row_pool());
    const auto end = tyr::planning::add_timepoint(network, row_pool());
    // A duration in (5, 8), the start at time 0.
    ASSERT_TRUE(network.constrain_between(start, end, strictly(5), strictly(8)));
    ASSERT_TRUE(network.constrain_between(Timepoint(0), start, at_most(0), at_most(0)));
    EXPECT_EQ(read(network).earliest(end), strictly(5));
    EXPECT_EQ(read(network).latest(end), strictly(8));
    EXPECT_DOUBLE_EQ(read(network).earliest_time(end), 5 + temporal_epsilon);
    // <= 5 beside > 5 leaves nothing; < 8 is tighter than <= 8, so it stays.
    const auto before = read(network).distance(start, end);
    EXPECT_FALSE(network.constrain(start, end, at_most(5)));
    EXPECT_EQ(read(network).distance(start, end), before);
    ASSERT_TRUE(network.constrain(start, end, at_most(8)));
    EXPECT_EQ(read(network).distance(start, end), strictly(8));
    // >= 5 at the end is looser than > 5.
    ASSERT_TRUE(network.constrain(end, start, at_most(-5)));
    EXPECT_EQ(read(network).earliest(end), strictly(5));
}

/// A strict bound against an equal non-strict one in the other direction: [x, x] is fine, (x, x] is empty.
TEST(TyrTests, TemporalNetworkRejectsAnEmptyOpenInterval)
{
    auto network = origin();
    const auto a = tyr::planning::add_timepoint(network, row_pool());
    const auto b = tyr::planning::add_timepoint(network, row_pool());
    ASSERT_TRUE(network.constrain_between(a, b, at_most(3), at_most(3)));
    auto open = origin();
    const auto c = tyr::planning::add_timepoint(open, row_pool());
    const auto d = tyr::planning::add_timepoint(open, row_pool());
    EXPECT_FALSE(open.constrain_between(c, d, strictly(3), at_most(3)));
    EXPECT_FALSE(empty(formalism::Interval { at_most(3), at_most(3) }));
    EXPECT_TRUE(empty(formalism::Interval { strictly(3), at_most(3) }));
    EXPECT_TRUE(empty(formalism::Interval { at_most(3), strictly(3) }));
    EXPECT_FALSE(empty(formalism::Interval { strictly(3), strictly(4) }));
}
}  // namespace
}  // namespace tyr::tests::planning_temporal_network
