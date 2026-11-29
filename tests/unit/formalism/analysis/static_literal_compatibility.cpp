// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "formalism/analysis/static_literal_compatibility.hpp"

#include "tyr/formalism/analysis/variable_domain.hpp"
#include "tyr/formalism/declarations.hpp"

#include <gtest/gtest.h>
#include <initializer_list>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::tests
{
namespace
{
using Object = urd::index<tyr::formalism::Object>;

struct FakeObjectView
{
    Object value;

    [[nodiscard]] Object index() const noexcept { return value; }
};

struct FakePredicateView
{
    ygg::uint_t value;

    [[nodiscard]] ygg::uint_t index() const noexcept { return value; }
};

// A term read through a repository is the variant of an object's view and a parameter, as tyr's TermView.
using FakeTermView = std::variant<FakeObjectView, ygg::uint_t>;

struct FakeAtomView
{
    FakePredicateView predicate_;
    urd::Store<urd::sequence<FakeTermView>> terms_;

    [[nodiscard]] FakePredicateView predicate() const noexcept { return predicate_; }

    [[nodiscard]] const auto& terms() const noexcept { return terms_; }
};

struct FakeLiteralView
{
    bool polarity_;
    FakeAtomView atom_;

    [[nodiscard]] bool polarity() const noexcept { return polarity_; }

    [[nodiscard]] const FakeAtomView& atom() const noexcept { return atom_; }
};

struct FakeRow
{
    urd::Store<urd::sequence<FakeObjectView>> objects;

    /// Its objects, as a row's view resolves them (resolve<Object>()).
    template<typename T>
    [[nodiscard]] const auto& resolve() const noexcept
    { return objects; }
};

struct FakeGroundAtomView
{
    FakePredicateView predicate_;
    FakeRow row_;

    [[nodiscard]] FakePredicateView predicate() const noexcept { return predicate_; }

    [[nodiscard]] const FakeRow& row() const noexcept { return row_; }
};

FakeTermView parameter(ygg::uint_t index) { return FakeTermView(index); }

FakeTermView constant(ygg::uint_t index) { return FakeTermView(FakeObjectView { Object(index) }); }

FakeLiteralView literal(bool polarity, ygg::uint_t predicate, std::initializer_list<FakeTermView> terms)
{ return FakeLiteralView { polarity, FakeAtomView { FakePredicateView { predicate }, terms } }; }

FakeGroundAtomView atom(ygg::uint_t predicate, std::initializer_list<ygg::uint_t> objects)
{
    auto result = FakeGroundAtomView { FakePredicateView { predicate }, {} };
    for (const auto object : objects)
        result.row_.objects.push_back(FakeObjectView { Object(object) });
    return result;
}

tyr::formalism::analysis::VariableDomain domain(std::initializer_list<ygg::uint_t> values)
{
    auto result = tyr::formalism::analysis::VariableDomain {};
    for (const auto value : values)
        result.objects.emplace_back(value);
    return result;
}
}

TEST(TyrAnalysisStaticLiteralCompatibility, ProjectsSupportedStaticTuplesExactlyWhenArityAllows)
{
    using Compatibility = tyr::formalism::analysis::detail::StaticLiteralCompatibility;

    {
        const auto compatibility =
            Compatibility(std::vector { literal(true, 0, { parameter(0), constant(9), parameter(0), parameter(1) }) },
                          std::vector { atom(0, { 1, 9, 1, 2 }), atom(0, { 3, 8, 3, 4 }), atom(0, { 5, 9, 6, 7 }), atom(1, { 8, 9, 8, 9 }) },
                          tyr::formalism::analysis::VariableDomainList { domain({ 1, 3, 5 }), domain({ 2, 4, 7 }) },
                          10);

        ASSERT_TRUE(compatibility.is_satisfiable());
        EXPECT_TRUE(compatibility.unary_compatible(0, Object(1)));
        EXPECT_TRUE(compatibility.unary_compatible(1, Object(2)));
        EXPECT_FALSE(compatibility.unary_compatible(0, Object(3)));
        EXPECT_FALSE(compatibility.unary_compatible(0, Object(5)));
        EXPECT_TRUE(compatibility.binary_compatible(0, Object(1), 1, Object(2)));
        EXPECT_FALSE(compatibility.binary_compatible(0, Object(3), 1, Object(4)));
        EXPECT_FALSE(compatibility.binary_compatible(0, Object(5), 1, Object(7)));
    }

    {
        const auto negative_present = Compatibility(std::vector { literal(false, 0, { constant(9) }) },
                                                    std::vector { atom(0, { 9 }) },
                                                    tyr::formalism::analysis::VariableDomainList {},
                                                    10);
        const auto negative_absent = Compatibility(std::vector { literal(false, 0, { constant(9) }) },
                                                   std::vector { atom(0, { 8 }) },
                                                   tyr::formalism::analysis::VariableDomainList {},
                                                   10);
        const auto positive_present = Compatibility(std::vector { literal(true, 0, { constant(9) }) },
                                                    std::vector { atom(0, { 9 }) },
                                                    tyr::formalism::analysis::VariableDomainList {},
                                                    10);
        const auto positive_absent = Compatibility(std::vector { literal(true, 0, { constant(9) }) },
                                                   std::vector { atom(0, { 8 }) },
                                                   tyr::formalism::analysis::VariableDomainList {},
                                                   10);
        EXPECT_FALSE(negative_present.is_satisfiable());
        EXPECT_TRUE(negative_absent.is_satisfiable());
        EXPECT_TRUE(positive_present.is_satisfiable());
        EXPECT_FALSE(positive_absent.is_satisfiable());
    }

    {
        const auto compatibility = Compatibility(std::vector { literal(false, 0, { parameter(0), constant(9) }) },
                                                 std::vector { atom(0, { 1, 9 }), atom(0, { 2, 9 }), atom(0, { 3, 8 }), atom(1, { 4, 9 }) },
                                                 tyr::formalism::analysis::VariableDomainList { domain({ 1, 2, 3, 4 }) },
                                                 10);
        EXPECT_FALSE(compatibility.unary_compatible(0, Object(1)));
        EXPECT_FALSE(compatibility.unary_compatible(0, Object(2)));
        EXPECT_TRUE(compatibility.unary_compatible(0, Object(3)));
        EXPECT_TRUE(compatibility.unary_compatible(0, Object(4)));
    }

    {
        const auto compatibility = Compatibility(std::vector { literal(false, 0, { parameter(0), parameter(1), constant(9) }) },
                                                 std::vector { atom(0, { 1, 2, 9 }), atom(0, { 2, 1, 9 }), atom(0, { 1, 1, 8 }) },
                                                 tyr::formalism::analysis::VariableDomainList { domain({ 1, 2 }), domain({ 1, 2 }) },
                                                 10);
        EXPECT_TRUE(compatibility.unary_compatible(0, Object(1)));
        EXPECT_FALSE(compatibility.binary_compatible(0, Object(1), 1, Object(2)));
        EXPECT_FALSE(compatibility.binary_compatible(1, Object(1), 0, Object(2)));
        EXPECT_TRUE(compatibility.binary_compatible(0, Object(1), 1, Object(1)));
    }

    {
        const auto compatibility = Compatibility(std::vector { literal(false, 0, { parameter(0), parameter(1), parameter(2) }) },
                                                 std::vector { atom(0, { 1, 2, 3 }) },
                                                 tyr::formalism::analysis::VariableDomainList { domain({ 1 }), domain({ 2 }), domain({ 3 }) },
                                                 4);
        EXPECT_TRUE(compatibility.unary_compatible(0, Object(1)));
        EXPECT_TRUE(compatibility.binary_compatible(0, Object(1), 1, Object(2)));
        EXPECT_TRUE(compatibility.binary_compatible(0, Object(1), 2, Object(3)));
        EXPECT_TRUE(compatibility.binary_compatible(1, Object(2), 2, Object(3)));
    }

    {
        const auto compatibility =
            Compatibility(std::vector { literal(true, 0, { parameter(0), parameter(1) }), literal(true, 1, { parameter(0), parameter(1) }) },
                          std::vector { atom(0, { 2, 17 }), atom(0, { 31, 2 }), atom(1, { 2, 17 }), atom(1, { 31, 17 }) },
                          tyr::formalism::analysis::VariableDomainList { domain({ 2, 31 }), domain({ 2, 17 }) },
                          32);

        EXPECT_TRUE(compatibility.unary_compatible(0, Object(2)));
        EXPECT_TRUE(compatibility.unary_compatible(0, Object(31)));
        EXPECT_FALSE(compatibility.unary_compatible(0, Object(3)));
        EXPECT_TRUE(compatibility.unary_compatible(1, Object(17)));
        EXPECT_FALSE(compatibility.unary_compatible(1, Object(2)));
        EXPECT_TRUE(compatibility.binary_compatible(0, Object(2), 1, Object(17)));
        EXPECT_FALSE(compatibility.binary_compatible(0, Object(31), 1, Object(17)));
        EXPECT_TRUE(compatibility.binary_compatible(1, Object(17), 0, Object(2)));
    }

    {
        const auto compatibility = Compatibility(std::vector { literal(true, 0, { parameter(0) }) },
                                                 std::vector { atom(0, { 17 }) },
                                                 tyr::formalism::analysis::VariableDomainList { domain({ 17 }) },
                                                 18);

        EXPECT_TRUE(compatibility.unary_compatible(1, Object(31)));
        EXPECT_TRUE(compatibility.binary_compatible(0, Object(17), 1, Object(31)));
        EXPECT_TRUE(compatibility.binary_compatible(2, Object(31), 1, Object(17)));
    }

    {
        const auto compatibility = Compatibility(urd::Store<urd::sequence<FakeLiteralView>> {},
                                                 urd::Store<urd::sequence<FakeGroundAtomView>> {},
                                                 tyr::formalism::analysis::VariableDomainList { domain({}) },
                                                 0);
        EXPECT_TRUE(compatibility.is_satisfiable());
        EXPECT_FALSE(compatibility.unary_compatible(0, Object(0)));
    }
}

}
