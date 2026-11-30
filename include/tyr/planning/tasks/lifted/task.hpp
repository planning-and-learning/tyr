// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_TASKS_LIFTED_TASK_HPP_
#define TYR_PLANNING_TASKS_LIFTED_TASK_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/static_state.hpp"
#include "tyr/planning/tasks/lifted/task_grounder_decl.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <cstdint>
#include <unordered_map>
#include <fmt/base.h>
#include <memory>
#include <optional>
#include <type_traits>
#include <yggdrasil/execution/declarations.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::planning
{

template<>
class Task<LiftedTag>
{
public:
    explicit Task(formalism::PlanningTask<LiftedTag> task);

    static TaskPtr<LiftedTag> create(formalism::PlanningTask<LiftedTag> task);

    GroundTaskInstantiationResult instantiate_ground_task(ygg::ExecutionContext& execution_context,
                                                          const GroundTaskInstantiationOptions& options = GroundTaskInstantiationOptions());

    /**
     * Getters
     */

    [[nodiscard]] const auto& formalism_task() const noexcept { return m_task; }

    [[nodiscard]] const auto& domain() const noexcept { return m_task.domain(); }

    [[nodiscard]] auto task() const noexcept { return m_task.task(); }

    /// This task's own layers over the formalism task's frozen repository and FDR context: what its search grounds
    /// and registers goes here.
    [[nodiscard]] const auto& fdr_context() const noexcept { return m_fdr_context; }

    [[nodiscard]] const auto& repository() const noexcept { return m_repository; }

    [[nodiscard]] const StaticState& static_state() const noexcept { return m_static_state; }

    [[nodiscard]] bool has_axioms() const noexcept;

    /// Whether an auxiliary function (a metric's accumulator) is total-time, not total-cost: by its index, found once.
    [[nodiscard]] bool is_total_time(urd::index<formalism::Function<formalism::AuxiliaryTag>> function) const noexcept
    { return m_total_time.has_value() && *m_total_time == function; }

    /// The accumulator its metric is where it is one alone (total-cost also where it has no metric), none where it is an
    /// expression over more: found once.
    [[nodiscard]] std::optional<MetricAccumulator> metric_accumulator() const noexcept { return m_metric_accumulator; }

    /// Whether it has a metric (without one, a transition costs one): found once.
    [[nodiscard]] bool has_metric() const noexcept { return m_has_metric; }

    /// Its formulas over the state trajectory and precondition preferences as monitors (PDDL 3; empty without them).
    [[nodiscard]] MonitorProgram& monitors() const noexcept { return *m_monitors; }

    /// The ground function term (reward) of PPDDL, where it has an initial value: an outcome's reward is its change.
    [[nodiscard]] std::optional<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>> reward() const noexcept { return m_reward; }


private:
    formalism::PlanningTask<LiftedTag> m_task;
    formalism::RepositoryPtr m_repository;
    formalism::FDRContextPtr m_fdr_context;

    StaticState m_static_state;
    std::optional<urd::index<formalism::Function<formalism::AuxiliaryTag>>> m_total_time;
    std::optional<MetricAccumulator> m_metric_accumulator;
    bool m_has_metric;
    std::optional<urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>> m_reward;
    /// Last: it reads the task (its repository and records) when made.
    std::shared_ptr<MonitorProgram> m_monitors;
};

/// A lifted task is serialized as the formalism task it was made from (pyyggdrasil.serialization).
template<class Archive>
void describe_fields(Archive& ar, std::type_identity<Task<LiftedTag>> /*type*/)
{
    ar.field("formalism_task", [](const auto& value) -> decltype(auto) { return (value.formalism_task()); });
}

}

template<>
struct fmt::formatter<tyr::planning::Task<::tyr::LiftedTag>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::planning::Task<::tyr::LiftedTag>& value, fmt::format_context& ctx) const;
};

#endif
