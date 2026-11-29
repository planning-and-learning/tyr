// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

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
        .def("fact", nb::overload_cast<AtomView<GroundTag, FluentTag>>(&FDRContext::fact), "atom"_a, nb::keep_alive<0, 1>())
        .def("variables", &FDRContext::variables);

    /**
     * PlanningDomain
     */

    {
        auto cls = nb::class_<PlanningDomain>(m, "PlanningDomain")  //
                       .def(nb::init<DomainView, RepositoryPtr, std::optional<std::filesystem::path>>(), "domain"_a, "repository"_a, "path"_a = nb::none())
                       .def("domain", &PlanningDomain::domain)
                       .def("repository", &PlanningDomain::repository)
                       .def("path", &PlanningDomain::path);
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
                       .def("task", &V::task)
                       .def("repository", &V::repository)
                       .def("fdr_context", &V::fdr_context, nb::rv_policy::reference_internal)
                       .def("domain", &V::domain, nb::rv_policy::reference_internal)
                       .def("path", &V::path)
                       .def("variable_domains", &V::variable_domains_view, nb::rv_policy::reference_internal);
        ygg::add_print(cls);
    }

    {
        using V = PlanningTask<GroundTag>;
        auto cls = nb::class_<V>(m, "GroundPlanningTask")  //
                       .def("task", &V::task)
                       .def("repository", &V::repository)
                       .def("fdr_context", &V::fdr_context, nb::rv_policy::reference_internal)
                       .def("domain", &V::domain, nb::rv_policy::reference_internal)
                       .def("path", &V::path);
        ygg::add_print(cls);
    }
}

}
