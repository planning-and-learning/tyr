// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/parser.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/invariants/synthesis.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"
#include "tyr/planning/tasks/lifted/task_grounder_decl.hpp"

#include <algorithm>
#include <filesystem>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <functional>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/store.hpp>
#include <yggdrasil/execution/onetbb.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formatting/cista_formatters.hpp>

namespace tyr::tests
{
namespace
{
using formalism::InvariantView;
using formalism::InvariantViewList;

std::filesystem::path ferry_domain() { return std::filesystem::path(BENCHMARKS_DIR) / "classical/tests/ferry/domain.pddl"; }

std::filesystem::path ferry_task() { return std::filesystem::path(BENCHMARKS_DIR) / "classical/tests/ferry/test-1.pddl"; }

urd::Store<urd::set<std::string>, urd::sorted> predicate_names(InvariantView invariant)
{
    auto result = urd::Store<urd::set<std::string>, urd::sorted> {};
    for (const auto atom : invariant.atoms())
        result.insert(fmt::format("{}", atom.predicate().name()));
    return result;
}

InvariantView find_invariant(const InvariantViewList& invariants, const urd::Store<urd::set<std::string>, urd::sorted>& names)
{
    const auto it = std::ranges::find_if(invariants, [&](InvariantView invariant) { return predicate_names(invariant) == names; });
    if (it == invariants.end())
        throw std::logic_error(fmt::format("no invariant over {}", fmt::join(names, ", ")));
    return *it;
}

/// The FDR variables of a ground task, each as its sorted atoms.
std::multiset<std::string> variable_texts(const planning::GroundTaskInstantiationResult& result)
{
    auto texts = std::multiset<std::string> {};
    for (const auto variable : result.task->fdr_context()->variables())
    {
        auto names = urd::Store<urd::sequence<std::string>> {};
        for (const auto atom : variable.atoms())
        {
            auto objects = urd::Store<urd::sequence<std::string>> {};
            for (const auto object : atom.row().template resolve<tyr::formalism::Object>())
                objects.push_back(fmt::format("{}", object.name()));
            names.push_back(fmt::format("{}({})", atom.predicate().name(), fmt::join(objects, ",")));
        }
        std::ranges::sort(names);
        texts.insert(fmt::format("{}", fmt::join(names, " ")));
    }
    return texts;
}

/// A lifted task and its domain's invariants, interned into the domain's repository before the task is parsed.
struct ParsedTask
{
    std::shared_ptr<planning::Task<LiftedTag>> lifted;
    InvariantViewList invariants;
};

ParsedTask parse(const std::filesystem::path& domain_file, const std::function<formalism::PlanningTask<LiftedTag>(formalism::Parser&)>& parse_task)
{
    auto parser = make_test_parser(domain_file);
    const auto domain = parser.domain();
    auto invariants = formalism::invariant::synthesize_invariants(domain.domain(), *domain.repository());
    return ParsedTask { planning::Task<LiftedTag>::create(parse_task(parser)), std::move(invariants) };
}

ParsedTask parse_ferry()
{
    return parse(ferry_domain(), [](formalism::Parser& parser) { return parser.parse_task(ferry_task()); });
}

/// The ferry invariants: car position, ferry contents and ferry location.
struct FerryInvariants
{
    InvariantView car;
    InvariantView contents;
    InvariantView location;

    explicit FerryInvariants(const InvariantViewList& invariants) :
        car(find_invariant(invariants, { "at", "on" })),
        contents(find_invariant(invariants, { "empty-ferry", "on" })),
        location(find_invariant(invariants, { "at-ferry" }))
    {
    }
};

planning::GroundTaskInstantiationResult ground(planning::Task<LiftedTag>& lifted, std::optional<InvariantViewList> invariant_order)
{
    auto context = ygg::ExecutionContext::create(1);
    auto options = planning::GroundTaskInstantiationOptions {};
    options.invariant_order = std::move(invariant_order);
    auto result = lifted.instantiate_ground_task(*context, options);
    if (!result.task)
        throw std::logic_error("grounding failed");
    return result;
}

}

TEST(TyrPlanningInvariantOrderTest, FerryContentsFirst)
{
    auto ferry = parse_ferry();
    auto& lifted = ferry.lifted;
    const auto invariants = FerryInvariants(ferry.invariants);

    EXPECT_EQ(variable_texts(ground(*lifted, InvariantViewList { invariants.contents, invariants.car, invariants.location })),
              (std::multiset<std::string> { "empty-ferry() on(car1) on(car2)",
                                            "at(car1,loc1) at(car1,loc3)",
                                            "at(car2,loc1) at(car2,loc3)",
                                            "at-ferry(loc1) at-ferry(loc3)" }));
}

TEST(TyrPlanningInvariantOrderTest, CarPositionsFirstLeavesEmptyFerrySingle)
{
    auto ferry = parse_ferry();
    auto& lifted = ferry.lifted;
    const auto invariants = FerryInvariants(ferry.invariants);

    EXPECT_EQ(variable_texts(ground(*lifted, InvariantViewList { invariants.car, invariants.location })),
              (std::multiset<std::string> { "at(car1,loc1) at(car1,loc3) on(car1)",
                                            "at(car2,loc1) at(car2,loc3) on(car2)",
                                            "at-ferry(loc1) at-ferry(loc3)",
                                            "empty-ferry()" }));
}

TEST(TyrPlanningInvariantOrderTest, EmptyOrderGivesOneVariablePerAtom)
{
    auto lifted = parse_ferry().lifted;

    for (const auto& text : variable_texts(ground(*lifted, InvariantViewList {})))
        EXPECT_EQ(text.find(' '), std::string::npos) << text;
}

TEST(TyrPlanningInvariantOrderTest, DisabledInvariantSynthesisIgnoresTheOrder)
{
    auto ferry = parse_ferry();
    auto& lifted = ferry.lifted;
    const auto invariants = FerryInvariants(ferry.invariants);
    auto context = ygg::ExecutionContext::create(1);
    auto options = planning::GroundTaskInstantiationOptions {};
    options.disable_invariant_synthesis = true;
    options.invariant_order = InvariantViewList { invariants.contents };

    const auto result = lifted->instantiate_ground_task(*context, options);

    ASSERT_NE(result.task, nullptr);
    for (const auto& text : variable_texts(result))
        EXPECT_EQ(text.find(' '), std::string::npos) << text;
}

TEST(TyrPlanningInvariantOrderTest, ViolatedInstanceStaysSingle)
{
    auto ferry = parse(ferry_domain(), [](formalism::Parser& parser) { return parser.parse_task(task_fixture("ferry/ferry-two-positions.pddl")); });
    auto& lifted = ferry.lifted;
    const auto invariants = FerryInvariants(ferry.invariants);

    // car1 is at two locations initially, so its instance is not a mutex; it does not fall through to ferry contents.
    const auto variables = variable_texts(ground(*lifted, InvariantViewList { invariants.car, invariants.contents, invariants.location }));

    EXPECT_TRUE(variables.contains("at(car1,loc1)") && variables.contains("at(car1,loc3)") && variables.contains("on(car1)"));
    EXPECT_TRUE(variables.contains("at(car2,loc1) at(car2,loc3) on(car2)"));
    EXPECT_TRUE(variables.contains("empty-ferry()"));
}

TEST(TyrPlanningInvariantOrderTest, RejectsDuplicateInvariants)
{
    auto ferry = parse_ferry();
    auto& lifted = ferry.lifted;
    const auto invariants = FerryInvariants(ferry.invariants);
    EXPECT_THROW(ground(*lifted, InvariantViewList { invariants.car, invariants.car }), std::invalid_argument);
}

TEST(TyrPlanningInvariantOrderTest, RejectsInvariantsOfAnotherParserOfTheSameDomain)
{
    auto ferry = parse_ferry();
    const auto other = parse_ferry();
    const auto foreign = FerryInvariants(other.invariants);

    // Interned into the other parser's repository, so they are not this domain's invariants.
    EXPECT_THROW(ground(*ferry.lifted, InvariantViewList { foreign.contents, foreign.car, foreign.location }), std::invalid_argument);
}

TEST(TyrPlanningInvariantOrderTest, RejectsInvariantsOfAnotherDomain)
{
    auto ferry = parse_ferry();
    const auto blocks_directory = std::filesystem::path(BENCHMARKS_DIR) / "classical/tests/blocks_4";
    const auto blocks = parse(blocks_directory / "domain.pddl", [&](formalism::Parser& parser) { return parser.parse_task(blocks_directory / "test-1.pddl"); });

    EXPECT_THROW(ground(*ferry.lifted, InvariantViewList { blocks.invariants.front() }), std::invalid_argument);
}

}
