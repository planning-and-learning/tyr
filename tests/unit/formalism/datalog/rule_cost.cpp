// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/rule_cost_data.hpp"
#include "tyr/formalism/datalog/rule_cost_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_data.hpp"
#include "tyr/formalism/function_term_data.hpp"
#include "tyr/formalism/parameters_data.hpp"
#include "tyr/formalism/repository.hpp"

#include <concepts>
#include <fmt/format.h>
#include <gtest/gtest.h>
#include <string>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <urd/store.hpp>

namespace tyr::tests::datalog_rule_cost
{

template<TaskKind T>
using Entity = tyr::formalism::RuleCost<T>;

template<typename T>
concept RuleCostRecord = requires(urd::data<Entity<T>>& data, const urd::index_view<Entity<T>, tyr::formalism::Repository>& view) {
    data.index;
    data.constant;
    data.terms;
    view.index();
    view.constant();
    view.terms();
};

static_assert(RuleCostRecord<::tyr::LiftedTag>);
static_assert(RuleCostRecord<::tyr::GroundTag>);
static_assert(std::same_as<urd::index_view<Entity<::tyr::LiftedTag>, tyr::formalism::Repository>, tyr::formalism::RuleCostView<::tyr::LiftedTag>>);
static_assert(std::totally_ordered<urd::data<Entity<::tyr::GroundTag>>>);

/// A cost prints as its constant, then its terms, joined by +; equal costs are one record.
TEST(TyrFormalismDatalogRuleCost, PrintsAsSum)
{
    namespace tf = tyr::formalism;
    auto repository = tf::Repository();
    const auto insert = [&](auto data) { return repository.insert(data).first; };

    const auto parameters = insert(urd::data<tf::Parameters> {});
    const auto move_card = insert(urd::data<tf::Function<tf::StaticTag>>(urd::flat_string(std::string("move-card")), 0));
    const auto term = insert(urd::data<tf::FunctionTerm<::tyr::LiftedTag, tf::StaticTag>>(parameters.index(), move_card.index(), tf::TermList {}));

    auto terms = urd::Store<urd::sequence<urd::index<tf::FunctionTerm<::tyr::LiftedTag, tf::StaticTag>>>, urd::flat> {};
    terms.push_back(term.index());
    const auto cost = insert(urd::data<tf::RuleCost<::tyr::LiftedTag>>(2, terms));

    EXPECT_EQ(cost.constant(), 2);
    EXPECT_EQ(cost.terms().size(), 1);
    EXPECT_EQ(fmt::format("{}", cost), fmt::format("2 + {}", term));
    EXPECT_EQ(fmt::format("{}", insert(urd::data<tf::RuleCost<::tyr::LiftedTag>>(1, {}))), "1");
    EXPECT_EQ(insert(urd::data<tf::RuleCost<::tyr::LiftedTag>>(2, terms)), cost);
}

}  // namespace tyr::tests::datalog_rule_cost
