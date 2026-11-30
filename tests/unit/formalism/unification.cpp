// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/unification/apply_substitution.hpp"
#include "tyr/formalism/unification/match.hpp"
#include "tyr/formalism/unification/match_result.hpp"
#include "tyr/formalism/unification/match_state.hpp"
#include "tyr/formalism/unification/match_term.hpp"
#include "tyr/formalism/unification/structure_traits.hpp"
#include "tyr/formalism/unification/substitution.hpp"

#include <cstddef>
#include <gtest/gtest.h>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::tests
{
namespace
{
using TermSubstitution = tyr::formalism::unification::SubstitutionFunction<tyr::formalism::Term>;

static_assert(tyr::formalism::unification::TermUnifiableStructure<tyr::formalism::Term>);

tyr::formalism::Term parameter(size_t index) { return tyr::formalism::Term(tyr::formalism::ParameterPosition(index)); }

tyr::formalism::Term object(size_t index) { return tyr::formalism::Term(urd::index<tyr::formalism::Object>(index)); }

void expect_term_eq(const tyr::formalism::Term& lhs, const tyr::formalism::Term& rhs) { EXPECT_EQ(lhs, rhs); }
}

TEST(TyrTests, TyrFormalismUnificationApplySubstitutionFixpoint)
{
    auto sigma = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 3);

    EXPECT_TRUE(sigma.assign(tyr::formalism::ParameterPosition(0), parameter(1)));
    EXPECT_TRUE(sigma.assign(tyr::formalism::ParameterPosition(1), object(7)));

    expect_term_eq(tyr::formalism::unification::apply_substitution(parameter(0), sigma), parameter(1));
    expect_term_eq(tyr::formalism::unification::apply_substitution_once(parameter(0), sigma), parameter(1));
    expect_term_eq(tyr::formalism::unification::apply_substitution_fixpoint(parameter(0), sigma), object(7));
    expect_term_eq(tyr::formalism::unification::apply_substitution_fixpoint(parameter(2), sigma), parameter(2));
}

TEST(TyrTests, TyrFormalismUnificationApplySubstitutionFixpointStopsOnCycle)
{
    auto sigma = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 2);

    EXPECT_TRUE(sigma.assign(tyr::formalism::ParameterPosition(0), parameter(1)));
    EXPECT_TRUE(sigma.assign(tyr::formalism::ParameterPosition(1), parameter(0)));

    expect_term_eq(tyr::formalism::unification::apply_substitution_fixpoint(parameter(0), sigma), parameter(0));
    expect_term_eq(tyr::formalism::unification::apply_substitution_fixpoint(parameter(1), sigma), parameter(1));
}

TEST(TyrTests, TyrFormalismUnificationComposeSubstitutions)
{
    auto inner = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 2);
    auto outer = TermSubstitution::from_range(tyr::formalism::ParameterPosition(1), 2);

    EXPECT_TRUE(inner.assign(tyr::formalism::ParameterPosition(0), parameter(1)));
    EXPECT_TRUE(outer.assign(tyr::formalism::ParameterPosition(1), object(4)));
    EXPECT_TRUE(outer.assign(tyr::formalism::ParameterPosition(2), object(9)));

    const auto composed = tyr::formalism::unification::compose_substitutions(outer, inner);

    ASSERT_TRUE(composed.contains_parameter(tyr::formalism::ParameterPosition(0)));
    ASSERT_TRUE(composed.contains_parameter(tyr::formalism::ParameterPosition(1)));
    ASSERT_TRUE(composed.contains_parameter(tyr::formalism::ParameterPosition(2)));

    ASSERT_TRUE(composed[tyr::formalism::ParameterPosition(0)].has_value());
    ASSERT_TRUE(composed[tyr::formalism::ParameterPosition(1)].has_value());
    ASSERT_TRUE(composed[tyr::formalism::ParameterPosition(2)].has_value());

    expect_term_eq(composed[tyr::formalism::ParameterPosition(0)].value(), object(4));
    expect_term_eq(composed[tyr::formalism::ParameterPosition(1)].value(), object(4));
    expect_term_eq(composed[tyr::formalism::ParameterPosition(2)].value(), object(9));

    expect_term_eq(tyr::formalism::unification::apply_substitution_fixpoint(parameter(0), composed), object(4));
    expect_term_eq(tyr::formalism::unification::apply_substitution_fixpoint(parameter(1), composed), object(4));
    expect_term_eq(tyr::formalism::unification::apply_substitution_fixpoint(parameter(2), composed), object(9));
}

TEST(TyrTests, TyrFormalismUnificationSubstitutionTryGet)
{
    auto sigma = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 2);

    ASSERT_NE(sigma.try_get(tyr::formalism::ParameterPosition(0)), nullptr);
    EXPECT_FALSE(sigma.try_get(tyr::formalism::ParameterPosition(0))->has_value());
    EXPECT_EQ(sigma.try_get(tyr::formalism::ParameterPosition(7)), nullptr);

    EXPECT_TRUE(sigma.assign(tyr::formalism::ParameterPosition(1), object(11)));

    auto* slot = sigma.try_get(tyr::formalism::ParameterPosition(1));
    ASSERT_NE(slot, nullptr);
    ASSERT_TRUE(slot->has_value());
    expect_term_eq(slot->value(), object(11));
    EXPECT_TRUE(sigma.is_bound(tyr::formalism::ParameterPosition(1)));
    EXPECT_FALSE(sigma.is_bound(tyr::formalism::ParameterPosition(0)));
}

TEST(TyrTests, TyrFormalismUnificationSubstitutionAssignOrCheckAndReset)
{
    auto sigma = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 2);

    EXPECT_TRUE(sigma.assign_or_check(tyr::formalism::ParameterPosition(0), object(5)));
    EXPECT_TRUE(sigma.assign_or_check(tyr::formalism::ParameterPosition(0), object(5)));
    EXPECT_FALSE(sigma.assign_or_check(tyr::formalism::ParameterPosition(0), object(6)));
    EXPECT_TRUE(sigma.is_bound(tyr::formalism::ParameterPosition(0)));
    expect_term_eq(sigma[tyr::formalism::ParameterPosition(0)].value(), object(5));

    EXPECT_TRUE(sigma.assign_or_check(tyr::formalism::ParameterPosition(1), parameter(0)));
    EXPECT_FALSE(sigma.is_identity());

    sigma.reset();

    EXPECT_TRUE(sigma.is_identity());
    EXPECT_FALSE(sigma.is_bound(tyr::formalism::ParameterPosition(0)));
    EXPECT_FALSE(sigma.is_bound(tyr::formalism::ParameterPosition(1)));
    EXPECT_TRUE(sigma.is_unbound(tyr::formalism::ParameterPosition(0)));
    EXPECT_TRUE(sigma.is_unbound(tyr::formalism::ParameterPosition(1)));
}

TEST(TyrTests, TyrFormalismUnificationSubstitutionForEachBindingAndIdentity)
{
    auto sigma = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 3);
    EXPECT_TRUE(sigma.is_identity());

    EXPECT_TRUE(sigma.assign(tyr::formalism::ParameterPosition(0), object(1)));
    EXPECT_TRUE(sigma.assign(tyr::formalism::ParameterPosition(2), object(2)));
    EXPECT_FALSE(sigma.is_identity());

    auto seen = urd::Store<urd::sequence<std::pair<tyr::formalism::ParameterPosition, tyr::formalism::Term>>> {};
    sigma.for_each_binding([&](const auto parameter, const auto& value) { seen.emplace_back(parameter, value); });

    ASSERT_EQ(seen.size(), 2);
    EXPECT_EQ(seen[0].first, tyr::formalism::ParameterPosition(0));
    expect_term_eq(seen[0].second, object(1));
    EXPECT_EQ(seen[1].first, tyr::formalism::ParameterPosition(2));
    expect_term_eq(seen[1].second, object(2));
}

TEST(TyrTests, TyrFormalismUnificationMatchTermBindsSigmaParameters)
{
    tyr::formalism::unification::TermMatchState state {
        .sigma = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 1),
        .counted = TermSubstitution {},
    };

    EXPECT_TRUE(tyr::formalism::unification::match_term(parameter(0), object(3), state));
    ASSERT_TRUE(state.sigma[tyr::formalism::ParameterPosition(0)].has_value());
    expect_term_eq(state.sigma[tyr::formalism::ParameterPosition(0)].value(), object(3));
}

TEST(TyrTests, TyrFormalismUnificationMatchTermRejectsConflictingBindings)
{
    tyr::formalism::unification::TermMatchState state {
        .sigma = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 1),
        .counted = TermSubstitution {},
    };

    EXPECT_TRUE(tyr::formalism::unification::match_term(parameter(0), object(3), state));
    EXPECT_FALSE(tyr::formalism::unification::match_term(parameter(0), object(4), state));
}

TEST(TyrTests, TyrFormalismUnificationMatchTermRequiresRigidEquality)
{
    tyr::formalism::unification::TermMatchState state {
        .sigma = TermSubstitution {},
        .counted = TermSubstitution {},
    };

    EXPECT_TRUE(tyr::formalism::unification::match_term(parameter(2), parameter(2), state));
    EXPECT_FALSE(tyr::formalism::unification::match_term(parameter(2), parameter(5), state));
    EXPECT_FALSE(tyr::formalism::unification::match_term(parameter(2), object(1), state));
}

TEST(TyrTests, TyrFormalismUnificationMatchExReportsFailure)
{
    auto sigma = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 1);
    tyr::formalism::unification::TermMatchState state { std::move(sigma), TermSubstitution {} };

    const auto result = tyr::formalism::unification::match_ex(parameter(0), object(8), std::move(state));

    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.failure, tyr::formalism::unification::MatchFailure::none);
    ASSERT_TRUE(result.state.value().sigma[tyr::formalism::ParameterPosition(0)].has_value());
    expect_term_eq(result.state.value().sigma[tyr::formalism::ParameterPosition(0)].value(), object(8));
}

TEST(TyrTests, TyrFormalismUnificationMatchExReportsStructureMismatch)
{
    auto sigma = TermSubstitution::from_range(tyr::formalism::ParameterPosition(0), 1);
    tyr::formalism::unification::TermMatchState state { std::move(sigma), TermSubstitution {} };

    const auto result = tyr::formalism::unification::match_ex(urd::Store<urd::sequence<tyr::formalism::Term>> { parameter(0) },
                                                              urd::Store<urd::sequence<tyr::formalism::Term>> { object(8), object(9) },
                                                              std::move(state));

    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(result.failure, tyr::formalism::unification::MatchFailure::structure_mismatch);
}

}  // namespace tyr::tests
