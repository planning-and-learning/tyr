// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// What distributed search's messages refer to by index, ground and lifted, for each test task, against the fixture
// (tests/support/generators/planning/algorithms/generate_message_vocabulary.py, written by another process): processes
// that build the same task must number it alike.

#include "planning/environments/deterministic/algorithms/search_engine/state_messages.hpp"
#include "planning/parser.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <boost/json.hpp>
#include <cctype>
#include <filesystem>
#include <gtest/gtest.h>
#include <optional>
#include <string>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/serialization/json_suite.hpp>

namespace tyr::tests
{
namespace
{

struct MessageVocabularyCase
{
    std::string name;
    std::filesystem::path domain_file;
    std::filesystem::path task_file;
    bool skipped;
    boost::json::value lifted;
    boost::json::value ground;
};

urd::Sequence<MessageVocabularyCase> load_cases()
{
    const auto suite = ygg::common::load_json_file(ygg::common::root_path() / "tests/support/data/planning/algorithms/message_vocabulary.json");
    auto result = urd::Sequence<MessageVocabularyCase> {};
    for (const auto& value : ygg::common::as_array(ygg::common::as_object(suite, "suite"), "cases", "suite"))
    {
        const auto& object = ygg::common::as_object(value, "case");
        const auto skipped = object.contains("skipped");
        result.push_back(
            MessageVocabularyCase { ygg::common::as_string(object, "name", "case"),
                                    ygg::common::resolve_path(std::filesystem::path(BENCHMARKS_DIR), ygg::common::as_string(object, "domain_file", "case")),
                                    ygg::common::resolve_path(std::filesystem::path(BENCHMARKS_DIR), ygg::common::as_string(object, "task_file", "case")),
                                    skipped,
                                    skipped ? boost::json::value {} : object.at("lifted"),
                                    skipped ? boost::json::value {} : object.at("ground") });
    }
    return result;
}

template<TaskKind Kind>
boost::json::array vocabulary(const planning::Task<Kind>& task)
{
    auto result = boost::json::array {};
    for (const auto& line : planning::detail::message_vocabulary(task))
        result.emplace_back(line);
    return result;
}

class MessageVocabularyTest : public ::testing::TestWithParam<MessageVocabularyCase>
{
};

TEST_P(MessageVocabularyTest, MatchesFixtureGroundAndLifted)
{
    const auto& test_case = GetParam();
    if (test_case.skipped)
        GTEST_SKIP() << "tyr does not parse it";
    const auto lifted = planning::Task<LiftedTag>::create(make_test_parser(test_case.domain_file).parse_task(test_case.task_file));
    EXPECT_EQ(boost::json::value(vocabulary(*lifted)), test_case.lifted) << "lifted";
    const auto ground = lifted->instantiate_ground_task({ .disable_goal_relevance = true }).task;
    ASSERT_TRUE(ground);
    EXPECT_EQ(boost::json::value(vocabulary(*ground)), test_case.ground) << "ground";
}

INSTANTIATE_TEST_SUITE_P(TyrPlanningMessageVocabulary,
                         MessageVocabularyTest,
                         ::testing::ValuesIn(load_cases()),
                         [](const ::testing::TestParamInfo<MessageVocabularyCase>& test_info)
                         {
                             auto name = test_info.param.name;
                             for (auto& character : name)
                                 if (!std::isalnum(static_cast<unsigned char>(character)))
                                     character = '_';
                             return name;
                         });
}
}
