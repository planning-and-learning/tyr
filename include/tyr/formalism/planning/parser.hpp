// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_PARSER_HPP_
#define TYR_FORMALISM_PLANNING_PARSER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/planning/planning_task.hpp"

#include <filesystem>
#include <loki/semantic/options.hpp>
#include <memory>
#include <optional>
#include <string>

namespace tyr::formalism
{
class Parser
{
public:
    Parser(const std::filesystem::path& domain_filepath,
           const loki::semantic::ParserOptions& options = loki::semantic::ParserOptions(),
           const loki::semantic::TranslatorOptions& translator_options = loki::semantic::TranslatorOptions());
    Parser(const std::string& domain_description,
           std::optional<std::filesystem::path> domain_filepath,
           const loki::semantic::ParserOptions& options = loki::semantic::ParserOptions(),
           const loki::semantic::TranslatorOptions& translator_options = loki::semantic::TranslatorOptions());

    PlanningTask<LiftedTag> parse_task(const std::filesystem::path& task_filepath,
                                       const loki::semantic::ParserOptions& options = loki::semantic::ParserOptions());
    PlanningTask<LiftedTag> parse_task(const std::string& task_description,
                                       std::optional<std::filesystem::path> task_filepath,
                                       const loki::semantic::ParserOptions& options = loki::semantic::ParserOptions());

    [[nodiscard]] PlanningDomain formalism_domain() const;

    Parser(const Parser&) = delete;
    Parser& operator=(const Parser&) = delete;
    Parser(Parser&&) noexcept;
    Parser& operator=(Parser&&) noexcept;
    ~Parser();

private:
    /// The loki parser and domain translation, kept out of this header: a parser is a high-level entity, and its
    /// includers need only the tyr domain and tasks.
    struct LokiState;

    std::unique_ptr<LokiState> m_loki;
    PlanningDomain m_domain;
};
}

#endif
