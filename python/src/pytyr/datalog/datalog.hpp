// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_DATALOG_DATALOG_HPP_
#define TYR_PYTHON_DATALOG_DATALOG_HPP_

#include "module.hpp"
#include "pytyr/module.hpp"

#include <memory>
#include <nanobind/make_iterator.h>
#include <nanobind/stl/chrono.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/shared_ptr.h>
#include <nanobind/stl/string.h>
#include <nanobind/stl/variant.h>
#include <nanobind/stl/vector.h>
#include <ranges>
#include <tyr/datalog/applicability.hpp>
#include <tyr/datalog/applicability_lifted.hpp>
#include <tyr/datalog/declarations.hpp>
#include <tyr/datalog/fact_sets.hpp>
#include <tyr/datalog/ground/contexts/program.hpp>
#include <tyr/datalog/ground/program.hpp>
#include <tyr/datalog/lifted/contexts/program.hpp>
#include <tyr/datalog/lifted/kckp/assignment.hpp>
#include <tyr/datalog/lifted/kckp/assignment_sets.hpp>
#include <tyr/datalog/lifted/kckp/consistency_graph.hpp>
#include <tyr/datalog/lifted/kckp/workspaces/rule.hpp>
#include <tyr/datalog/lifted/program.hpp>
#include <tyr/datalog/lifted/workspaces/facts.hpp>
#include <tyr/datalog/policies/annotation.hpp>
#include <tyr/datalog/policies/cost.hpp>
#include <tyr/datalog/policies/termination.hpp>
#include <tyr/datalog/solver.hpp>
#include <tyr/datalog/static_rule_filter.hpp>
#include <tyr/datalog/statistics/program.hpp>
#include <tyr/datalog/statistics/rule.hpp>
#include <urd/elements/copy.hpp>
#include <urd/python/owner.hpp>
#include <urd/python/sequences/sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <vefr/kckp/kckp.hpp>
#include <yggdrasil/execution/onetbb.hpp>
#include <yggdrasil/formalism/copy.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::datalog
{

using Interval = ygg::ClosedInterval<ygg::float_t>;

/// The facts of kind T, as tyr/datalog/fact_sets.hpp gives them: its predicates, a predicate's rows, whether a fact holds, a
/// function fact's value (where the kind has function facts); a mutable kind's take facts an evaluation starts from (insert:
/// stored where their repository reads them).
template<formalism::FactKind T>
void bind_tagged_fact_sets(nb::module_& m, const char* name)
{
    using namespace nb::literals;
    using Sets = TaggedFactSets<T>;

    auto cls = nb::class_<Sets>(m, name);
    cls.def("predicates", &predicates<T>, "Its predicates.")
        .def("rows", nb::overload_cast<const Sets&, formalism::PredicateView<T>>(&rows<T>), "predicate"_a, nb::rv_policy::reference_internal)
        .def("contains", nb::overload_cast<const Sets&, formalism::PredicateRowKey<T>>(&contains<T>), "fact"_a);
    if constexpr (has_function_facts<T>)
        cls.def("value", &value<T>, "fact"_a);
    if constexpr (boost::mp11::mp_contains<MutableTags, T>::value)
        cls.def("insert", nb::overload_cast<Sets&, formalism::PredicateRowView<T>>(&insert<T>), "fact"_a);
    if constexpr (std::same_as<T, formalism::FluentTag>)
        cls.def("insert", nb::overload_cast<Sets&, formalism::FunctionRowView<T>, const Interval&>(&insert<T>), "fact"_a, "interval"_a);
}

inline void bind_fact_sets(nb::module_& m)
{
    bind_tagged_fact_sets<formalism::StaticTag>(m, "StaticFactSets");
    bind_tagged_fact_sets<formalism::FluentTag>(m, "FluentFactSets");
    bind_tagged_fact_sets<formalism::DerivedTag>(m, "DerivedFactSets");
    nb::class_<MutableFactSets>(m, "MutableFactSets")
        .def_prop_ro("fluent", nb::overload_cast<>(&MutableFactSets::template get<formalism::FluentTag>), nb::rv_policy::reference_internal)
        .def_prop_ro("derived", nb::overload_cast<>(&MutableFactSets::template get<formalism::DerivedTag>), nb::rv_policy::reference_internal);
}

/// The facts of a kind's program workspaces: an evaluation's (fact_sets of the mutable kinds), and those its program
/// shares (fact_sets of the static kind).
template<TaskKind Kind>
void bind_task_facts(nb::module_& m)
{
    nb::class_<FactsWorkspace<Kind>>(m, "FactsWorkspace").def_ro("fact_sets", &FactsWorkspace<Kind>::fact_sets).def("reset", &FactsWorkspace<Kind>::reset);
    nb::class_<ConstFactsWorkspace<Kind>>(m, "ConstFactsWorkspace").def_ro("fact_sets", &ConstFactsWorkspace<Kind>::fact_sets);
}

/// The engine-independent annotation: a cost alone.
inline void bind_annotations(nb::module_& m)
{
    using namespace nb::literals;

    auto base_annotation_cls =
        nb::class_<BaseAnnotation>(m, "BaseAnnotation").def(nb::init<>()).def(nb::init<Cost>(), "cost"_a).def("cost", &BaseAnnotation::cost);
    urd::python::add_comparison(base_annotation_cls);
}

/// The witnesses name rule instances by RuleKey<Kind>: a ground rule's index, a lifted rule's (rule, binding) row.
template<TaskKind Kind>
void bind_task_annotations(nb::module_& m)
{
    using namespace nb::literals;
    using WitnessAnnotationT = WitnessAnnotation<Kind>;
    using PredicateAnnotationStore = PredicateAnnotations<Kind>;
    using PredicateKey = formalism::PredicateRowKey<formalism::FluentTag>;

    auto witness_annotation_cls = nb::class_<WitnessAnnotationT>(m, "WitnessAnnotation")
                                      .def(nb::init<RuleKey<Kind>, Cost>(), "rule_key"_a, "cost"_a)
                                      .def("rule_key", &WitnessAnnotationT::rule_key)
                                      .def("cost", &WitnessAnnotationT::cost);
    urd::python::add_comparison(witness_annotation_cls);

    nb::class_<PredicateAnnotationStore>(m, "PredicateAnnotations")
        .def(nb::init<>())
        .def("clear", &PredicateAnnotationStore::clear)
        .def("find",
             nb::overload_cast<PredicateKey>(&PredicateAnnotationStore::template find<formalism::FluentTag>, nb::const_),
             "binding"_a,
             nb::rv_policy::reference_internal);
}

inline void bind_policies(nb::module_& m)
{
    using namespace nb::literals;
    using SumMinCostAnnotation = MinCostAnnotationPolicy<SumAggregation>;
    using MaxMinCostAnnotation = MinCostAnnotationPolicy<MaxAggregation>;

    nb::class_<NoAnnotationPolicy>(m, "NoAnnotationPolicy").def(nb::init<>());
    nb::class_<SumMinCostAnnotation>(m, "SumMinCostAnnotationPolicy").def(nb::init<>());
    nb::class_<MaxMinCostAnnotation>(m, "MaxMinCostAnnotationPolicy").def(nb::init<>());

    nb::class_<NoTerminationPolicy>(m, "NoTerminationPolicy")
        .def(nb::init<>())
        .def("set_goals", &NoTerminationPolicy::set_goals, "goals"_a, "added_goals"_a = AddedGoals {})
        .def("goal", &NoTerminationPolicy::goal)
        .def("clear", &NoTerminationPolicy::clear);
    nb::class_<TerminationPolicy>(m, "TerminationPolicy")
        .def(nb::init<>())
        .def("set_goals", &TerminationPolicy::set_goals, "goals"_a, "added_goals"_a = AddedGoals {})
        .def("goal", &TerminationPolicy::goal)
        .def("clear", &TerminationPolicy::clear);

    // Its costs are all zero, of any rule: no cost or set_cost to bind.
    nb::class_<RuleCostPolicy>(m, "RuleCostPolicy").def(nb::init<>()).def("clear", &RuleCostPolicy::clear);
}

/// The policies that hold rule keys, RuleKey<Kind>, and so differ between the engines.
template<TaskKind Kind>
void bind_task_policies(nb::module_& m)
{
    using namespace nb::literals;
    using MaxMinCostAnnotation = MinCostAnnotationPolicy<MaxAggregation>;
    using MaxMinCostAnnotationWithAchievers = MinCostAnnotationWithAchieversPolicy<Kind, MaxAggregation>;
    using CostPolicy = RuleCostOverridePolicy<Kind>;

    bind_task_annotations<Kind>(m);

    nb::class_<MaxMinCostAnnotationWithAchievers, MaxMinCostAnnotation>(m, "MaxMinCostAnnotationWithAchieversPolicy")
        .def(nb::init<>())
        .def("clear_achievers", &MaxMinCostAnnotationWithAchievers::clear_achievers)
        .def(
            "find_achievers",
            &MaxMinCostAnnotationWithAchievers::template find_achievers<formalism::FluentTag>,
            "binding"_a,
            nb::rv_policy::reference_internal);

    // The credit of a rule instance (cost) is read during evaluation only, from the worker's rule instance.
    nb::class_<CostPolicy>(m, "RuleCostOverridePolicy")
        .def(nb::init<>())
        .def("clear", &CostPolicy::clear)
        .def("set_cost", &CostPolicy::set_cost, "rule"_a, "cost"_a);
}

template<TaskKind Kind, typename Workspace>
void bind_workspace(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    auto cls = nb::class_<Workspace>(m, name.c_str())
                   .def(nb::init<Program<Kind>&>(), "program"_a, nb::keep_alive<1, 2>())
                   .def_ro("const_workspace", &Workspace::const_workspace)
                   .def_ro("facts", &Workspace::facts)
                   .def_ro("annotations", &Workspace::annotations)
                   .def_ro("annotation_policy", &Workspace::annotation_policy)
                   .def_ro("termination_policy", &Workspace::tp)
                   .def_ro("cost_policy", &Workspace::cost_policy)
                   .def("clear_costs", &Workspace::clear_costs);

    cls.def("reset_evaluation", &Workspace::reset_evaluation);

    if constexpr (std::same_as<Kind, LiftedTag>)
    {
        cls.def_ro("workspace_repository", &Workspace::workspace_repository).def_ro("statistics", &Workspace::statistics);
    }
}

template<TaskKind Kind, typename Workspace, typename Context>
void bind_configuration(nb::module_& m, const char* prefix)
{
    using namespace nb::literals;
    const auto workspace_name = std::string(prefix) + "ProgramWorkspace";
    const auto context_name = std::string(prefix) + "ProgramExecutionContext";
    bind_workspace<Kind, Workspace>(m, workspace_name);

    auto cls = nb::class_<Context>(m, context_name.c_str());
    cls.def(nb::init<Workspace&>(), "workspace"_a, nb::keep_alive<1, 2>())
        .def("clear", &Context::clear)
        .def(
            "statistics",
            [](Context& self) -> auto&
            {
                if constexpr (std::same_as<Kind, GroundTag>)
                    return self.out().scheduler().statistics();
                else
                    return self.out().statistics();
            },
            nb::rv_policy::reference_internal);

    if constexpr (std::same_as<Kind, GroundTag>)
    {
        cls.def("initialize", static_cast<void (Context::*)()>(&Context::initialize))
            .def("initialize",
                 &Context::template initialize<urd::Store<urd::sequence<formalism::AtomView<GroundTag, formalism::FluentTag>>>>,
                 "fluent_atoms"_a);
    }

    m.def("compute_model",
          static_cast<void (*)(Context&, ygg::ExecutionContext&)>(&execute_model),
          "context"_a,
          "execution_context"_a,
          nb::call_guard<nb::gil_scoped_release>());
}

template<TaskKind Kind, typename AP, typename TP, typename CP>
void bind_configuration(nb::module_& m, const char* prefix)
{
    using Workspace = ProgramWorkspace<Kind, AP, TP, CP>;
    using Context = ProgramExecutionContext<Kind, AP, TP, CP>;
    bind_configuration<Kind, Workspace, Context>(m, prefix);
}

template<TaskKind Kind>
void bind_common_configurations(nb::module_& m)
{
    bind_configuration<Kind, NoAnnotationPolicy, NoTerminationPolicy, RuleCostPolicy>(m, "Unannotated");
    bind_configuration<Kind, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy, RuleCostPolicy>(m, "Sum");
    bind_configuration<Kind, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy, RuleCostPolicy>(m, "SumGoal");
    bind_configuration<Kind, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy, RuleCostPolicy>(m, "Max");
    bind_configuration<Kind, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy, RuleCostPolicy>(m, "MaxGoal");
    bind_configuration<Kind, MinCostAnnotationPolicy<SumAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<Kind>>(m, "SumOverride");
    bind_configuration<Kind, MinCostAnnotationPolicy<SumAggregation>, TerminationPolicy, RuleCostOverridePolicy<Kind>>(m, "SumGoalOverride");
    bind_configuration<Kind, MinCostAnnotationPolicy<MaxAggregation>, NoTerminationPolicy, RuleCostOverridePolicy<Kind>>(m, "MaxOverride");
    bind_configuration<Kind, MinCostAnnotationPolicy<MaxAggregation>, TerminationPolicy, RuleCostOverridePolicy<Kind>>(m, "MaxGoalOverride");
    bind_configuration<Kind, MinCostAnnotationWithAchieversPolicy<Kind, MaxAggregation>, TerminationPolicy, RuleCostPolicy>(m, "MaxAchieverGoal");
    bind_configuration<Kind, MinCostAnnotationWithAchieversPolicy<Kind, MaxAggregation>, TerminationPolicy, RuleCostOverridePolicy<Kind>>(
        m,
        "MaxAchieverGoalOverride");
}

}

#endif
