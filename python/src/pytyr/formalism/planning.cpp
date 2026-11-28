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

#include "planning/bindings.hpp"
#include "planning/module.hpp"
#include "pytyr/module.hpp"
#include "tyr/formalism/planning/analysis/domains_view.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/planning_task.hpp"

#include <cstddef>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/vector.h>
#include <optional>
#include <urd/python/sequences/sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::formalism
{

/**
 * bind_planning_module_definitions
 */

void bind_planning_module_definitions(nb::module_& m)
{
    using namespace nb::literals;
    bind_parser(m);

    nb::enum_<OptimizationDirection>(m, "OptimizationDirection")
        .value("Minimize", OptimizationDirection::Minimize)
        .value("Maximize", OptimizationDirection::Maximize);
    nb::enum_<RequirementKind>(m, "RequirementKind")
        .value("Strips", RequirementKind::Strips)
        .value("Typing", RequirementKind::Typing)
        .value("NegativePreconditions", RequirementKind::NegativePreconditions)
        .value("DisjunctivePreconditions", RequirementKind::DisjunctivePreconditions)
        .value("Equality", RequirementKind::Equality)
        .value("ExistentialPreconditions", RequirementKind::ExistentialPreconditions)
        .value("UniversalPreconditions", RequirementKind::UniversalPreconditions)
        .value("QuantifiedPreconditions", RequirementKind::QuantifiedPreconditions)
        .value("Adl", RequirementKind::Adl)
        .value("ConditionalEffects", RequirementKind::ConditionalEffects)
        .value("Fluents", RequirementKind::Fluents)
        .value("NumericFluents", RequirementKind::NumericFluents)
        .value("ActionCosts", RequirementKind::ActionCosts)
        .value("DurativeActions", RequirementKind::DurativeActions)
        .value("DerivedPredicates", RequirementKind::DerivedPredicates)
        .value("NonDeterministic", RequirementKind::NonDeterministic)
        .value("ProbabilisticEffects", RequirementKind::ProbabilisticEffects)
        .value("DurationInequalities", RequirementKind::DurationInequalities)
        .value("TimedInitialLiterals", RequirementKind::TimedInitialLiterals)
        .value("Rewards", RequirementKind::Rewards)
        .value("Preferences", RequirementKind::Preferences)
        .value("Constraints", RequirementKind::Constraints)
        .value("Mdp", RequirementKind::Mdp)
        .value("TrajectoryFormulas", RequirementKind::TrajectoryFormulas);

    /**
     * Common
     */

    ygg::bind_unsigned_integer<FDRValue>(m, "FDRValue");

    /**
     * Invariants
     */

    invariant::bind_invariants(m);

    /**
     * Domains
     */

    bind_variable_domains(m);

    bind_planning_formalism(m);

    /**
     * FDRContext
     */

    nb::class_<FDRContext>(m, "FDRContext")  //
        .def(nb::new_([](RepositoryPtr repository) { return std::make_shared<FDRContext>(std::move(repository)); }), "repository"_a)
        .def(nb::new_([](const urd::Store<urd::sequence<urd::Store<urd::sequence<AtomView<GroundTag, FluentTag>>>>>& ground_mutex_groups,
                         RepositoryPtr repository) { return std::make_shared<FDRContext>(ground_mutex_groups, std::move(repository)); }),
             "ground_mutex_groups"_a,
             "repository"_a)
        .def("get_fact", nb::overload_cast<AtomView<GroundTag, FluentTag>>(&FDRContext::get_fact), "atom"_a, nb::keep_alive<0, 1>())
        .def("get_variables", &FDRContext::get_variables);

    /**
     * PlanningDomain
     */

    {
        auto cls = nb::class_<PlanningDomain>(m, "PlanningDomain")  //
                       .def(nb::init<DomainView, RepositoryPtr, std::optional<std::filesystem::path>>(), "domain"_a, "repository"_a, "path"_a = nb::none())
                       .def("get_domain", &PlanningDomain::get_domain)
                       .def("get_repository", &PlanningDomain::get_repository)
                       .def("get_path", &PlanningDomain::get_path);
        ygg::add_print(cls);
    }

    {
        using V = PlanningTask<LiftedTag>;
        auto cls = nb::class_<V>(m, "LiftedPlanningTask")  //
                       .def(nb::new_([](TaskView<LiftedTag> task,
                                        FDRContextPtr fdr_context,
                                        RepositoryPtr repository,
                                        PlanningDomain planning_domain,
                                        std::optional<std::filesystem::path> path)
                                     { return V(task, std::move(fdr_context), std::move(repository), std::move(planning_domain), std::move(path)); }),
                            "task"_a,
                            "fdr_context"_a,
                            "repository"_a,
                            "planning_domain"_a,
                            "path"_a = nb::none())
                       .def("get_task", &V::get_task)
                       .def("get_repository", &V::get_repository)
                       .def("get_fdr_context", &V::get_fdr_context, nb::rv_policy::reference_internal)
                       .def("get_domain", &V::get_domain, nb::rv_policy::reference_internal)
                       .def("get_path", &V::get_path)
                       .def("get_variable_domains", &V::get_variable_domains_view, nb::rv_policy::reference_internal);
        ygg::add_print(cls);
    }

    {
        using V = PlanningTask<GroundTag>;
        auto cls = nb::class_<V>(m, "GroundPlanningTask")  //
                       .def("get_task", &V::get_task)
                       .def("get_repository", &V::get_repository)
                       .def("get_fdr_context", &V::get_fdr_context, nb::rv_policy::reference_internal)
                       .def("get_domain", &V::get_domain, nb::rv_policy::reference_internal)
                       .def("get_path", &V::get_path);
        ygg::add_print(cls);
    }
}

}
