// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_DECLARATIONS_HPP_
#define TYR_FORMALISM_PLANNING_DECLARATIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <boost/mp11/bind.hpp>
#include <boost/mp11/algorithm.hpp>
#include <memory>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>
#include <yggdrasil/formalism/builder.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formalism/row_view_concepts.hpp>

namespace tyr::formalism
{

using EffectFamilyList = urd::Store<urd::sequence<EffectFamily>>;

inline bool is_compatible_effect_family(EffectFamily lhs, EffectFamily rhs)
{
    if (lhs == EffectFamily::None || rhs == EffectFamily::None)
        return true;  ///< first effect

    if (lhs == rhs)
        return lhs != EffectFamily::Assign;  ///< disallow double assignment.

    return false;  ///< disallow mixing assign, additive, or multiplicative
}

struct FDRAction
{
};

struct FDRAxiom
{
};

/**
 * Declaration-only view aliases.
 *
 * Include repository.hpp before constructing, storing, or accessing views.
 */
/// An action of environment E, and an action of any (the interned variant: ActionVariantView).
template<TaskKind T, EnvironmentTag E>
using ActionView = urd::index_view<Action<T, E>, Repository>;
template<TaskKind T>
using ActionVariantView = urd::index_view<ActionVariant<T>, Repository>;
template<TaskKind T>
using ActionVariantViewList = urd::Store<urd::sequence<ActionVariantView<T>>>;

template<TaskKind T>
using AxiomView = urd::index_view<Axiom<T>, Repository>;
template<TaskKind T>
using AxiomViewList = urd::Store<urd::sequence<AxiomView<T>>>;

using ActionRowView = ygg::RowView<ActionVariant<LiftedTag>, Repository>;
using ActionRowBuilderView =
    urd::borrowed_view<ygg::Row<ActionVariant<LiftedTag>>, Repository, urd::builder<ygg::Row<ActionVariant<LiftedTag>>, Repository>>;
/// A view of an action binding: an interned row (ActionRowView) or a row being built (ActionRowBuilderView).
template<typename T>
concept ActionRowViewConcept = ygg::RowViewConcept<T, ActionVariant<LiftedTag>>;
using AxiomRowView = ygg::RowView<Axiom<LiftedTag>, Repository>;

template<TaskKind T>
using ConditionalEffectView = urd::index_view<ConditionalEffect<T>, Repository>;
template<TaskKind T>
using ConditionalEffectListView = urd::resolved_range<urd::flat_vector<urd::index<ConditionalEffect<T>>>, Repository>;
template<TaskKind T>
using ConditionalEffectViewList = urd::Store<urd::sequence<urd::index_view<ConditionalEffect<T>, Repository>>>;

template<TaskKind T>
using ConjunctiveEffectView = urd::index_view<ConjunctiveEffect<T>, Repository>;

template<TaskKind T, NatureEnvironment E>
using OutcomeView = urd::index_view<Outcome<T, E>, Repository>;

template<TaskKind T, OneOfEnvironment E>
using OneOfEffectView = urd::index_view<OneOfEffect<T, E>, Repository>;

template<TaskKind T, ChanceEnvironment E>
using ProbabilisticEffectView = urd::index_view<ProbabilisticEffect<T, E>, Repository>;

template<TaskKind T, EnvironmentTag E>
using DurativeActionView = urd::index_view<DurativeAction<T, E>, Repository>;

/// A view of what an ActionVariant holds: one of the views of an action or a durative action of any environment.
template<TaskKind T>
using ActionViewVariant = boost::mp11::mp_apply<
    std::variant,
    boost::mp11::mp_transform_q<boost::mp11::mp_bind_back<urd::index_view, Repository>, boost::mp11::mp_append<ActionTypes<T>, DurativeActionTypes<T>>>>;

using TimedLiteralView = urd::index_view<TimedLiteral, Repository>;

/// A record of a formula over the state trajectory read through the repository.
template<typename R>
using ConstraintRecordView = urd::index_view<R, Repository>;

template<TaskKind T>
using StateConstraintView = urd::index_view<StateConstraint<T>, Repository>;
template<TaskKind T, MultiConstraintOperator O>
using MultiConstraintView = urd::index_view<MultiConstraint<T, O>, Repository>;
template<TaskKind T, QuantifiedConstraintOperator O>
using QuantifiedConstraintView = urd::index_view<QuantifiedConstraint<T, O>, Repository>;
template<TaskKind T, UnaryConstraintOperator O>
using UnaryConstraintView = urd::index_view<UnaryConstraint<T, O>, Repository>;
template<TaskKind T, BinaryConstraintOperator O>
using BinaryConstraintView = urd::index_view<BinaryConstraint<T, O>, Repository>;
template<TaskKind T, BoundedConstraintOperator O>
using BoundedConstraintView = urd::index_view<BoundedConstraint<T, O>, Repository>;
template<TaskKind T, BoundedBinaryConstraintOperator O>
using BoundedBinaryConstraintView = urd::index_view<BoundedBinaryConstraint<T, O>, Repository>;
template<TaskKind T, IntervalConstraintOperator O>
using IntervalConstraintView = urd::index_view<IntervalConstraint<T, O>, Repository>;
template<TaskKind T, IntervalBinaryConstraintOperator O>
using IntervalBinaryConstraintView = urd::index_view<IntervalBinaryConstraint<T, O>, Repository>;
template<TaskKind T>
using PreferenceConstraintView = urd::index_view<PreferenceConstraint<T>, Repository>;

/// A formula over the state trajectory read through the repository: the view of the record it holds.
template<TaskKind T>
using ConstraintView = boost::mp11::mp_rename<boost::mp11::mp_transform<ConstraintRecordView, ConstraintTypes<T>>, std::variant>;
template<TaskKind T>
using ConstraintListView = urd::resolved_range<urd::flat_vector<Constraint<T>>, Repository>;

using InitialOutcomeView = urd::index_view<InitialOutcome, Repository>;

using DomainView = urd::index_view<Domain, Repository>;

template<FactKind T>
using FDRFactView = urd::borrowed_view<FDRFact<T>, Repository>;
template<FactKind T>
using FDRFactListView = urd::resolved_range<urd::flat_vector<urd::data<FDRFact<T>>>, Repository>;
template<FactKind T>
using FDRFactViewList = urd::Store<urd::sequence<FDRFactView<T>>>;

template<FactKind T>
using FDRVariableView = urd::index_view<FDRVariable<T>, Repository>;
template<FactKind T>
using FDRVariableViewList = urd::Store<urd::sequence<FDRVariableView<T>>>;

using InvariantView = urd::index_view<Invariant, Repository>;
using InvariantViewList = urd::Store<urd::sequence<InvariantView>>;

template<TaskKind T>
using MonitorView = urd::index_view<Monitor<T>, Repository>;
template<TaskKind T>
using MonitorViewList = urd::Store<urd::sequence<MonitorView<T>>>;

using MetricView = urd::index_view<Metric, Repository>;

template<TaskKind T>
using TaskView = urd::index_view<Task<T>, Repository>;
template<TaskKind T>
using TaskListView = urd::resolved_range<urd::flat_vector<urd::index<Task<T>>>, Repository>;

class FDRContext;
using FDRContextPtr = std::shared_ptr<FDRContext>;
class PlanningDomain;
template<TaskKind T>
class PlanningTask;

}

#endif
