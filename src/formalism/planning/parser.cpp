// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/parser.hpp"

#include "loki_to_tyr.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <algorithm>
#include <filesystem>
#include <functional>
#include <loki/formalism/domain_view.hpp>
#include <loki/formalism/enums.hpp>
#include <loki/formalism/requirement_view.hpp>
#include <loki/semantic/options.hpp>
#include <loki/semantic/parser.hpp>
#include <loki/semantic/translator.hpp>
#include <memory>
#include <optional>
#include <string>
#include <urd/repr/values/std_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/io/project_path.hpp>

namespace tyr::formalism
{
namespace lf = loki::formalism;

Parser::Parser(const std::filesystem::path& domain_filepath,
               const loki::semantic::ParserOptions& options,
               const loki::semantic::TranslatorOptions& translator_options) :
    Parser(ygg::common::read_file(domain_filepath), domain_filepath, options, translator_options)
{
}

struct Parser::LokiState
{
    loki::semantic::Parser parser;
    loki::semantic::TranslatorOptions translator_options;
    loki::semantic::DomainTranslationResult domain_translation_result;
    /// Whether the domain declares :action-costs (its translation infers requirements anew): total-cost is then the
    /// accumulator, otherwise an ordinary function.
    bool action_costs;

    LokiState(const std::string& domain_description,
              const loki::semantic::ParserOptions& options,
              const loki::semantic::TranslatorOptions& translator_options_) :
        parser(domain_description, options),
        translator_options(translator_options_),
        domain_translation_result(loki::semantic::translate(parser.domain(), translator_options)),
        action_costs(std::ranges::any_of(parser.domain().requirements(),
                                         [](const auto requirement) { return requirement.kind() == loki::formalism::RequirementKind::ActionCosts; }))
    {
    }

    /// A translator of the domain's tasks: total-cost an ordinary function where the domain does not declare :action-costs.
    [[nodiscard]] LokiToTyrTranslator translator() const
    {
        auto result = LokiToTyrTranslator();
        if (!action_costs)
            result.make_total_cost_fluent();
        return result;
    }
};

Parser::Parser(const std::string& domain_description,
               std::optional<std::filesystem::path> domain_filepath,
               const loki::semantic::ParserOptions& options,
               const loki::semantic::TranslatorOptions& translator_options) :
    m_loki(std::make_unique<LokiState>(domain_description, options, translator_options)),
    m_domain(m_loki->translator().translate(m_loki->domain_translation_result.translated_domain(), std::move(domain_filepath)))
{
}

Parser::Parser(Parser&&) noexcept = default;
Parser& Parser::operator=(Parser&&) noexcept = default;
Parser::~Parser() = default;

PlanningTask<LiftedTag> Parser::parse_task(const std::filesystem::path& task_filepath, const loki::semantic::ParserOptions& options)
{ return parse_task(ygg::common::read_file(task_filepath), task_filepath, options); }

PlanningTask<LiftedTag>
Parser::parse_task(const std::string& task_description, std::optional<std::filesystem::path> task_filepath, const loki::semantic::ParserOptions&)
{
    const auto task_translation_result =
        loki::semantic::translate(m_loki->parser.parse_task(task_description), m_loki->domain_translation_result, m_loki->translator_options);
    const auto task = task_translation_result.translated_task();

    // A predicate only the task's timed initial literals or probabilistic initial effects change is fluent in this task,
    // likewise a function its probabilistic initial effects change: its domain translated again so.
    auto fluent = urd::Store<urd::set<std::string>, urd::sorted>();
    for (const auto predicate : m_domain.domain().predicates<FluentTag>())
        fluent.insert(predicate.name().str());
    auto fluent_functions = urd::Store<urd::set<std::string>, urd::sorted>();
    for (const auto function : m_domain.domain().functions<FluentTag>())
        fluent_functions.insert(function.name().str());
    auto changed = urd::Store<urd::set<std::string>, urd::sorted>();
    auto changed_functions = urd::Store<urd::set<std::string>, urd::sorted>();
    const auto change = [&](const std::string& name)
    {
        if (!fluent.contains(name))
            changed.insert(name);
    };
    for (const auto timed_literal : task.timed_initial_literals())
        change(timed_literal.literal().atom().predicate().name().str());
    std::function<void(loki::formalism::EffectView)> change_effect = [&](loki::formalism::EffectView effect)
    {
        std::visit(
            [&]<typename T>(const T& part)
            {
                if constexpr (std::is_same_v<T, lf::EntityView<lf::Effect<lf::AndTag>>>)
                {
                    for (const auto nested : part.effects())
                        change_effect(nested);
                }
                else if constexpr (std::is_same_v<T, lf::EntityView<lf::Effect<lf::LiteralTag>>>)
                {
                    change(part.literal().atom().predicate().name().str());
                }
                else if constexpr (std::is_same_v<T, lf::EntityView<lf::Effect<lf::NumericTag>>>)
                {
                    const auto name = part.function().function().name().str();
                    if (!fluent_functions.contains(name))
                        changed_functions.insert(name);
                }
            },
            effect);
    };
    for (const auto effect : task.initial_effects())
        for (const auto alternative : effect.alternatives())
            change_effect(alternative.effect());

    if (changed.empty() && changed_functions.empty())
        return m_loki->translator().translate(task, m_domain, std::move(task_filepath));
    const auto translator = [&]
    {
        auto result = m_loki->translator();
        for (const auto& name : changed)
            result.make_fluent(name);
        for (const auto& name : changed_functions)
            result.make_fluent_function(name);
        return result;
    };
    const auto domain = translator().translate(m_loki->domain_translation_result.translated_domain(), m_domain.path());
    return translator().translate(task, domain, std::move(task_filepath));
}

PlanningDomain Parser::domain() const { return m_domain; }

}
