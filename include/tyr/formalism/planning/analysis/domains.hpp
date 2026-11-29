// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_ANALYSIS_DOMAINS_HPP_
#define TYR_FORMALISM_PLANNING_ANALYSIS_DOMAINS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/analysis/domains_view.hpp"
#include "tyr/formalism/planning/analysis/variable_domains.hpp"
#include "tyr/formalism/planning/declarations.hpp"

#include <urd/elements/equal_to.hpp>
#include <urd/elements/hash.hpp>

namespace tyr::formalism::analysis
{
TaskVariableDomains compute_variable_domains(formalism::TaskView<LiftedTag> task);

TaskVariableDomainsView compute_variable_domain_views(const TaskVariableDomains& domains, const formalism::Repository& repository);
}

#endif
