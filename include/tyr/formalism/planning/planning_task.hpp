// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_PLANNING_TASK_HPP_
#define TYR_FORMALISM_PLANNING_PLANNING_TASK_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/planning/task_view.hpp"

#include <concepts>
#include <filesystem>
#include <fmt/base.h>
#include <memory>
#include <optional>
#include <type_traits>
#include <variant>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::formalism::analysis
{
struct TaskVariableDomains;
struct TaskVariableDomainsView;
}

namespace tyr::formalism
{

template<TaskKind T>
class PlanningTask
{
public:
    /// The task as parsed or grounded, frozen: its repository and FDR context are shared and never written again (a
    /// planning Task writes into its own layers over them).
    PlanningTask(TaskView<T> task,
                 std::shared_ptr<const FDRContext> fdr_context,
                 std::shared_ptr<const Repository> repository,
                 PlanningDomain domain,
                 std::optional<std::filesystem::path> path = std::nullopt);

    [[nodiscard]] const auto& repository() const noexcept { return m_repository; }

    [[nodiscard]] auto task() const noexcept { return m_task; }

    [[nodiscard]] const auto& fdr_context() const noexcept { return m_fdr_context; }

    [[nodiscard]] const auto& domain() const noexcept { return m_domain; }

    [[nodiscard]] const auto& path() const noexcept { return m_path; }

    [[nodiscard]] const analysis::TaskVariableDomains& variable_domains() const noexcept
        requires std::same_as<T, LiftedTag>;
    [[nodiscard]] const analysis::TaskVariableDomainsView& variable_domains_view() const noexcept
        requires std::same_as<T, LiftedTag>;

    /// The variable domains of a lifted task, and their views; a ground task has none. Defined in planning_task.cpp, so
    /// that the sources including this header complete none of their maps (brokkr's template rules, rule 6).
    struct VariableDomains;

private:
    std::shared_ptr<const Repository> m_repository;
    TaskView<T> m_task;
    std::shared_ptr<const FDRContext> m_fdr_context;
    PlanningDomain m_domain;
    std::optional<std::filesystem::path> m_path;
    [[no_unique_address]] std::conditional_t<std::same_as<T, LiftedTag>, std::shared_ptr<const VariableDomains>, std::monostate> m_variable_domains;
};

/// A parsed task is serialized as its task, its domain and the path it was read from (pyyggdrasil.serialization).
template<class Archive, TaskKind Kind>
void describe_fields(Archive& ar, std::type_identity<PlanningTask<Kind>> /*type*/)
{
    ar.field("task", [](const auto& value) -> decltype(auto) { return (value.task()); });
    ar.field("domain", [](const auto& value) -> decltype(auto) { return (value.domain()); });
    ar.field("path", [](const auto& value) -> decltype(auto) { return (value.path()); });
}

}

/// A planning task: its domain, then its problem.
template<tyr::TaskKind T>
struct fmt::formatter<tyr::formalism::PlanningTask<T>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::formalism::PlanningTask<T>& value, fmt::format_context& context) const;
};

#endif
