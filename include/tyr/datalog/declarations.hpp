// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_DECLARATIONS_HPP_
#define TYR_DATALOG_DECLARATIONS_HPP_

#include "tyr/datalog/policies/aggregation.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <boost/mp11.hpp>
#include <concepts>
#include <cstdint>
#include <type_traits>
#include <yggdrasil/core/family.hpp>

namespace tyr::datalog
{
/// The fact kinds a rule head derives: each head structure (head updates, annotations, cost buckets, achievers) is held
/// once per kind, a mutable kind more is one more tag here.
using MutableTags = boost::mp11::mp_list<formalism::FluentTag, formalism::DerivedTag>;

namespace details
{
template<template<typename> class M, typename Tags>
struct FamilyOver;

template<template<typename> class M, typename... Fs>
struct FamilyOver<M, boost::mp11::mp_list<Fs...>>
{
    struct type : ygg::Family<M, Fs...>
    {
        using Family = ygg::Family<M, Fs...>;
        using Family::Family;

        template<formalism::FactKind F>
        [[nodiscard]] M<F>& get(F /*kind*/) noexcept
        { return Family::template get<F>(); }

        template<formalism::FactKind F>
        [[nodiscard]] const M<F>& get(F /*kind*/) const noexcept
        { return Family::template get<F>(); }
    };
};
}

/// One M<F> for each mutable fact kind F (MutableTags), reached by get(F {}).
template<template<typename> class M>
using MutableFamily = typename details::FamilyOver<M, MutableTags>::type;

template<formalism::FactKind T>
class PredicateAssignmentSet;
template<formalism::FactKind T>
class PredicateAssignmentSets;
template<formalism::FactKind T>
class FunctionAssignmentSet;
template<formalism::FactKind T>
class FunctionAssignmentSets;

template<formalism::FactKind T>
struct TaggedAssignmentSets;

class AssignmentSets;

template<formalism::FactKind T>
struct TaggedFactSets;

class FactSets;

enum class SchedulerIterationTrigger : std::uint8_t
{
    AnnotationImproved,
    FactChanged
};

/// What a witness names as the rule instance that derived a fact: a ground rule is its own instance, a lifted one is
/// instantiated by a binding of its variables, its (rule, objects) row.
template<TaskKind Kind>
using RuleKey = std::conditional_t<std::same_as<Kind, GroundTag>, urd::index<formalism::Rule<GroundTag>>, formalism::RuleRowKey>;

class StaticConsistencyGraph;
template<TaskKind Kind>
class Program;
class NoAnnotationPolicy;
template<AggregationFunctionConcept AggregationFunction>
class MinCostAnnotationPolicy;
template<TaskKind Kind, AggregationFunctionConcept AggregationFunction>
class MinCostAnnotationWithAchieversPolicy;
class NoTerminationPolicy;
class TerminationPolicy;
class RuleCostPolicy;
template<TaskKind Kind>
class RuleCostOverridePolicy;

template<TaskKind Kind>
struct FactsWorkspace;
template<TaskKind Kind>
struct ConstFactsWorkspace;
template<TaskKind Kind, typename AP = NoAnnotationPolicy, typename TP = NoTerminationPolicy, typename CP = RuleCostPolicy>
struct ProgramWorkspace;
template<TaskKind Kind>
struct ConstProgramWorkspace;
template<TaskKind Kind, typename AP = NoAnnotationPolicy, typename TP = NoTerminationPolicy, typename CP = RuleCostPolicy>
class Stepper;
template<TaskKind Kind>
struct RuleWorkspace;
template<TaskKind Kind>
struct ConstRuleWorkspace;
template<TaskKind Kind, typename AP = NoAnnotationPolicy, typename TP = NoTerminationPolicy, typename CP = RuleCostPolicy>
struct ProgramExecutionContext;
template<TaskKind Kind>
class Scheduler;
template<>
class Scheduler<GroundTag>;
template<>
class Scheduler<LiftedTag>;

class TypedRuleSchedulerStratum;

struct ProgramStatistics;
struct RuleStatistics;
struct AggregatedRuleStatistics;
struct RuleWorkerStatistics;
struct AggregatedRuleWorkerStatistics;

namespace details
{
template<formalism::FactKind T>
struct Literals;
}

struct VertexAssignment;
struct EdgeAssignment;

}

#endif
