/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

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
