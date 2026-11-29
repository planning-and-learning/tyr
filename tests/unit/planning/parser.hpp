// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_TESTS_PLANNING_PARSER_HPP_
#define TYR_TESTS_PLANNING_PARSER_HPP_

#include "tyr/formalism/planning/parser.hpp"

#include <filesystem>
#include <loki/semantic/options.hpp>

namespace tyr::tests
{

inline formalism::Parser make_test_parser(const std::filesystem::path& domain_file,
                                          const loki::semantic::ParserOptions& parser_options = loki::semantic::ParserOptions())
{ return formalism::Parser(domain_file, parser_options); }

/// A task fixture file: tests/support/data/planning/tasks/<path>.
inline std::filesystem::path task_fixture(const std::filesystem::path& path)
{ return std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/tasks" / path; }

}

#endif
