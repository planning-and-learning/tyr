// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/planning_task.hpp"

#include "tyr/formalism/planning/analysis/domains.hpp"
#include "tyr/formalism/planning/analysis/domains_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"

namespace tyr::formalism
{
template<TaskKind T>
struct PlanningTask<T>::VariableDomains
{
    analysis::TaskVariableDomains domains;
    analysis::TaskVariableDomainsView view;
};

namespace
{
std::monostate make_variable_domains(TaskView<GroundTag>, const Repository&) { return {}; }

std::shared_ptr<const PlanningTask<LiftedTag>::VariableDomains> make_variable_domains(TaskView<LiftedTag> task, const Repository& repository)
{
    using VariableDomains = PlanningTask<LiftedTag>::VariableDomains;
    auto domains = analysis::compute_variable_domains(task);
    auto view = analysis::compute_variable_domain_views(domains, repository);
    return std::make_shared<const VariableDomains>(VariableDomains { std::move(domains), std::move(view) });
}
}

template<TaskKind T>
PlanningTask<T>::PlanningTask(TaskView<T> task,
                              std::shared_ptr<const FDRContext> fdr_context,
                              std::shared_ptr<const Repository> repository,
                              PlanningDomain domain,
                              std::optional<std::filesystem::path> path) :
    TaskView<T>(task),
    m_repository(std::move(repository)),
    m_fdr_context(std::move(fdr_context)),
    m_domain(std::move(domain)),
    m_path(std::move(path)),
    m_variable_domains(make_variable_domains(task, *m_repository))
{
    if (&this->context() != m_repository.get())
        throw std::invalid_argument("Task context does not match the given Repository.");
}

template<TaskKind T>
const analysis::TaskVariableDomains& PlanningTask<T>::variable_domains() const noexcept
    requires std::same_as<T, LiftedTag>
{ return m_variable_domains->domains; }

template<TaskKind T>
const analysis::TaskVariableDomainsView& PlanningTask<T>::variable_domains_view() const noexcept
    requires std::same_as<T, LiftedTag>
{ return m_variable_domains->view; }

template class PlanningTask<LiftedTag>;
template class PlanningTask<GroundTag>;

}
