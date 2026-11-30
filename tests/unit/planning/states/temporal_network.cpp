// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/temporal_network_builder.hpp"

#include <array>
#include <cstddef>
#include <gtest/gtest.h>

namespace tyr::tests::planning_temporal_network
{
namespace
{
using tyr::planning::TemporalBound;
using TemporalNetwork = tyr::planning::TemporalNetworkBuilder;
using tyr::planning::temporal_epsilon;
using tyr::planning::Timepoint;
using tyr::planning::temporal_unbounded;

/// A bound that admits its value, and one that excludes it.
constexpr TemporalBound at_most(ygg::float_t value) { return TemporalBound { value, false }; }

constexpr TemporalBound strictly(ygg::float_t value) { return TemporalBound { value, true }; }

/// Durations, release times and orderings propagate to the earliest times; latest times stay unbounded without deadlines.
TEST(TyrTests, TemporalNetworkPropagatesEarliestTimes)
{
    auto network = TemporalNetwork();
    const auto start = network.add_timepoint();
    const auto end = network.add_timepoint();
    ASSERT_TRUE(network.constrain_between(start, end, at_most(2), at_most(5)));  // a duration in [2, 5]
    ASSERT_TRUE(network.constrain(start, Timepoint(0), at_most(-1)));                       // the start at time 1 or later
    EXPECT_DOUBLE_EQ(network.earliest(start).value, 1);
    EXPECT_DOUBLE_EQ(network.earliest(end).value, 3);
    EXPECT_EQ(network.latest(end), temporal_unbounded);

    // A happening after the end, separated by epsilon.
    const auto next = network.add_timepoint();
    ASSERT_TRUE(network.constrain(next, end, at_most(-temporal_epsilon)));
    EXPECT_NEAR(network.earliest(next).value, 3 + temporal_epsilon, 1e-12);
}

/// A constraint that contradicts the network is rejected and leaves it unchanged.
TEST(TyrTests, TemporalNetworkRejectsInconsistency)
{
    auto network = TemporalNetwork();
    const auto start = network.add_timepoint();
    const auto end = network.add_timepoint();
    ASSERT_TRUE(network.constrain_between(start, end, at_most(2), at_most(5)));
    const auto before = std::array { network.distance(start, end), network.distance(end, start) };
    EXPECT_FALSE(network.constrain(start, end, at_most(1)));  // shorter than its minimum duration
    EXPECT_EQ(network.distance(start, end), before[0]);
    EXPECT_EQ(network.distance(end, start), before[1]);
    // A deadline before the earliest end.
    ASSERT_TRUE(network.constrain(start, Timepoint(0), at_most(-1)));
    EXPECT_FALSE(network.constrain(Timepoint(0), end, at_most(2)));
}

/// Projecting out a timepoint keeps what the network implies about the others.
TEST(TyrTests, TemporalNetworkProjectsExactly)
{
    auto network = TemporalNetwork();
    const auto a = network.add_timepoint();
    const auto b = network.add_timepoint();
    const auto c = network.add_timepoint();
    ASSERT_TRUE(network.constrain_between(a, b, at_most(1), at_most(2)));
    ASSERT_TRUE(network.constrain_between(b, c, at_most(3), at_most(4)));
    const auto kept = std::array<Timepoint, 3> { Timepoint(0), a, c };
    auto bounds = tyr::planning::TemporalNetworkBuilder::Bounds {};
    network.project(kept, bounds);
    ASSERT_EQ(network.size(), 3);
    // c - a in [4, 6], through the projected-out b.
    EXPECT_DOUBLE_EQ(network.distance(Timepoint(1), Timepoint(2)).value, 6);
    EXPECT_DOUBLE_EQ(network.distance(Timepoint(2), Timepoint(1)).value, -4);
}

/// Strict bounds: they add strictly, tie-break tighter than non-strict ones, and a cycle of value 0 through a strict edge
/// is inconsistent; a schedule chooses a strictly bounded time epsilon inside.
TEST(TyrTests, TemporalNetworkKeepsStrictBounds)
{
    auto network = TemporalNetwork();
    const auto start = network.add_timepoint();
    const auto end = network.add_timepoint();
    // A duration in (5, 8), the start at time 0.
    ASSERT_TRUE(network.constrain_between(start, end, strictly(5), strictly(8)));
    ASSERT_TRUE(network.constrain_between(Timepoint(0), start, at_most(0), at_most(0)));
    EXPECT_EQ(network.earliest(end), strictly(5));
    EXPECT_EQ(network.latest(end), strictly(8));
    EXPECT_DOUBLE_EQ(network.earliest_time(end), 5 + temporal_epsilon);
    // <= 5 beside > 5 leaves nothing; < 8 is tighter than <= 8, so it stays.
    const auto before = network.distance(start, end);
    EXPECT_FALSE(network.constrain(start, end, at_most(5)));
    EXPECT_EQ(network.distance(start, end), before);
    ASSERT_TRUE(network.constrain(start, end, at_most(8)));
    EXPECT_EQ(network.distance(start, end), strictly(8));
    // >= 5 at the end is looser than > 5.
    ASSERT_TRUE(network.constrain(end, start, at_most(-5)));
    EXPECT_EQ(network.earliest(end), strictly(5));
}

/// A strict bound against an equal non-strict one in the other direction: [x, x] is fine, (x, x] is empty.
TEST(TyrTests, TemporalNetworkRejectsAnEmptyOpenInterval)
{
    auto network = TemporalNetwork();
    const auto a = network.add_timepoint();
    const auto b = network.add_timepoint();
    ASSERT_TRUE(network.constrain_between(a, b, at_most(3), at_most(3)));
    auto open = TemporalNetwork();
    const auto c = open.add_timepoint();
    const auto d = open.add_timepoint();
    EXPECT_FALSE(open.constrain_between(c, d, strictly(3), at_most(3)));
    EXPECT_TRUE(TemporalBound::admits(at_most(3), at_most(3)));
    EXPECT_FALSE(TemporalBound::admits(strictly(3), at_most(3)));
    EXPECT_FALSE(TemporalBound::admits(at_most(3), strictly(3)));
    EXPECT_TRUE(TemporalBound::admits(strictly(3), strictly(4)));
}
}  // namespace
}  // namespace tyr::tests::planning_temporal_network
