// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_FORMALISM_PLANNING_LOKI_TO_TYR_HPP_
#define TYR_SRC_FORMALISM_PLANNING_LOKI_TO_TYR_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/declarations.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <loki/formalism/conditions.hpp>
#include <loki/formalism/constraints.hpp>
#include <loki/formalism/declarations.hpp>
#include <loki/formalism/effects.hpp>
#include <loki/formalism/function_expressions.hpp>
#include <loki/formalism/term.hpp>
#include <optional>
#include <ranges>
#include <string>
#include <unordered_set>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <variant>
#include <vector>

namespace tyr::formalism
{

using PredicateViewVariant = std::variant<PredicateView<StaticTag>, PredicateView<FluentTag>, PredicateView<DerivedTag>>;

using AtomViewVariant = std::variant<AtomView<LiftedTag, StaticTag>, AtomView<LiftedTag, FluentTag>, AtomView<LiftedTag, DerivedTag>>;

using LiteralViewVariant = std::variant<LiteralView<LiftedTag, StaticTag>, LiteralView<LiftedTag, FluentTag>, LiteralView<LiftedTag, DerivedTag>>;

using GroundAtomViewVariant = std::variant<AtomView<GroundTag, StaticTag>, AtomView<GroundTag, FluentTag>, AtomView<GroundTag, DerivedTag>>;

using GroundAtomOrFactViewVariant = std::variant<AtomView<GroundTag, StaticTag>, AtomView<GroundTag, DerivedTag>, FDRFactView<FluentTag>>;

using GroundLiteralViewVariant = std::variant<LiteralView<GroundTag, StaticTag>, LiteralView<GroundTag, FluentTag>, LiteralView<GroundTag, DerivedTag>>;

using GroundLiteralOrFactViewVariant =
    std::variant<LiteralView<GroundTag, StaticTag>, LiteralView<GroundTag, DerivedTag>, std::pair<FDRFactView<FluentTag>, bool>>;

using FunctionViewVariant = std::variant<FunctionView<StaticTag>, FunctionView<FluentTag>, FunctionView<TotalCostTag>, FunctionView<TotalTimeTag>>;

using FunctionTermViewVariant =
    std::variant<FunctionTermView<LiftedTag, StaticTag>, FunctionTermView<LiftedTag, FluentTag>, FunctionTermView<LiftedTag, TotalCostTag>, FunctionTermView<LiftedTag, TotalTimeTag>>;

using GroundFunctionTermViewVariant =
    std::variant<FunctionTermView<GroundTag, StaticTag>, FunctionTermView<GroundTag, FluentTag>, FunctionTermView<GroundTag, TotalCostTag>, FunctionTermView<GroundTag, TotalTimeTag>>;

using GroundFunctionTermValueViewVariant =
    std::variant<FunctionTermValueView<GroundTag, StaticTag>, FunctionTermValueView<GroundTag, FluentTag>, FunctionTermValueView<GroundTag, TotalCostTag>>;

using NumericEffectViewVariant = std::variant<NumericEffectView<LiftedTag, FluentTag>, NumericEffectView<LiftedTag, TotalCostTag>>;

class LokiToTyrTranslator
{
private:
    /* Computed in prepare step */

    // For type analysis of predicates.
    urd::Store<urd::set<std::string>, urd::stable_refs> m_fluent_predicates;   ///< Fluent predicates that appear in an effect
    urd::Store<urd::set<std::string>, urd::stable_refs> m_derived_predicates;  ///< Derived predicates

    // For type analysis of functions.
    urd::Store<urd::set<std::string>, urd::stable_refs>
        m_fexpr_functions;  ///< Functions that appear in a lifted function expression, i.e., numeric effect or constraint
    urd::Store<urd::set<std::string>, urd::stable_refs> m_effect_function_skeletons;  ///< Functions that appear in an effect

    template<std::ranges::input_range Range>
    void prepare(const Range& range)
    {
        std::for_each(std::begin(range), std::end(range), [&](auto&& arg) { this->prepare(arg); });
    }

    template<typename T>
    void prepare(const std::optional<T>& element)
    {
        if (element.has_value())
        {
            this->prepare(element.value());
        }
    }

    void prepare(loki::formalism::FunctionSkeletonView function_skeleton);
    void prepare(loki::formalism::ObjectView object);
    void prepare(loki::formalism::ParameterView parameter);
    void prepare(loki::formalism::PredicateView predicate);
    void prepare(loki::formalism::RequirementView element);
    void prepare(loki::formalism::TypeView type);
    void prepare(loki::formalism::VariableView element);
    void prepare(loki::formalism::TermView term);
    void prepare(loki::formalism::AtomView atom);
    void prepare(loki::formalism::LiteralView literal);
    void prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::NumberTag>> element);
    void prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::BinaryTag>> function_expression);
    void prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::MultiTag>> function_expression);
    void prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::UnaryTag>> function_expression);
    /// Not supported yet, rejected: without these, the variant's converting constructor would make them recurse.
    void prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::DurationTag>> function_expression);
    void prepare(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::IsViolatedTag>> function_expression);
    void prepare(loki::formalism::FunctionTermView function_expression);
    void prepare(loki::formalism::FunctionExpressionView function_expression);
    void prepare(loki::formalism::ConditionView condition);
    void prepare(loki::formalism::EffectView effect);
    void prepare(loki::formalism::ActionView action);
    void prepare(loki::formalism::DurativeActionView action);
    void prepare(loki::formalism::AxiomView axiom);
    void prepare(loki::formalism::DomainView domain);
    void prepare(loki::formalism::InitialFunctionValueView function_value);
    void prepare(loki::formalism::MetricView metric);
    void prepare(loki::formalism::ConstraintView constraint);
    void prepare(loki::formalism::TaskView problem);

    /**
     * Common translations.
     */

    struct ParameterPositionMapping
    {
        ParameterPositionMapping() = default;

        urd::Store<urd::map<urd::index<Variable>, ParameterPosition>> map;
        /// The variables in scope, by parameter index: the parameters of the lifted atoms and function terms built now.
        urd::flat_vector<urd::index<Variable>> variables;

        void push_parameters(const urd::flat_vector<urd::index<Variable>>& parameters);

        void pop_parameters(const urd::flat_vector<urd::index<Variable>>& parameters);

        ParameterPosition lookup_parameter_position(urd::index<Variable> variable);
    };

    ParameterPositionMapping m_param_map;
    /// The time point of a durative action being translated (its start, over all, its end): conditions and effects
    /// timed at it are translated, others skipped; none outside a durative action, where a timed part is rejected.
    std::optional<loki::formalism::TimeSpecifier> m_time;
    /// The duration constraints that are numeric constraints over ?duration (not bounds: for_each_duration_bound), at the
    /// time point being translated: a condition at it holds them too.
    std::vector<loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>>> m_duration_constraints;
    /// Whether the domain has durative actions: then total-time is the time elapsed, its metric's accumulator.
    bool m_temporal = false;

    template<std::ranges::input_range Range, typename Output>
    void translate_common(const Range& input, Builder& builder, Repository& context, Output& output)
    {
        if constexpr (std::ranges::sized_range<Range>)
            output.reserve(output.size() + std::ranges::size(input));
        for (auto&& element : input)
            output.emplace_back() = this->translate_common(element, builder, context);
    }

    FunctionViewVariant translate_common(loki::formalism::FunctionSkeletonView element, Builder& builder, Repository& context);

    urd::index<Object> translate_common(loki::formalism::ObjectView element, Builder& builder, Repository& context);

    urd::index<Variable> translate_common(loki::formalism::ParameterView element, Builder& builder, Repository& context);

    PredicateViewVariant translate_common(loki::formalism::PredicateView element, Builder& builder, Repository& context);

    urd::index<Variable> translate_common(loki::formalism::VariableView element, Builder& builder, Repository& context);

    /**
     * Lifted translation.
     */

    template<std::ranges::input_range Range, typename Output>
    void translate_lifted(const Range& input, Builder& builder, Repository& context, Output& output)
    {
        if constexpr (std::ranges::sized_range<Range>)
            output.reserve(output.size() + std::ranges::size(input));
        for (auto&& element : input)
            output.emplace_back() = this->translate_lifted(element, builder, context);
    }

    Term translate_lifted(loki::formalism::TermView element, Builder& builder, Repository& context);

    AtomViewVariant translate_lifted(loki::formalism::AtomView element, Builder& builder, Repository& context);

    LiteralViewVariant translate_lifted(loki::formalism::LiteralView element, Builder& builder, Repository& context);

    FunctionExpression<LiftedTag> translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::NumberTag>> element,
                                                   Builder& builder,
                                                   Repository& context);

    FunctionExpression<LiftedTag> translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::BinaryTag>> element,
                                                   Builder& builder,
                                                   Repository& context);

    FunctionExpression<LiftedTag> translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::MultiTag>> element,
                                                   Builder& builder,
                                                   Repository& context);

    FunctionExpression<LiftedTag> translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::UnaryTag>> element,
                                                   Builder& builder,
                                                   Repository& context);
    FunctionExpression<LiftedTag> translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::DurationTag>> element,
                                                   Builder& builder,
                                                   Repository& context);
    FunctionExpression<LiftedTag> translate_lifted(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::IsViolatedTag>> element,
                                                   Builder& builder,
                                                   Repository& context);

    FunctionExpression<LiftedTag> translate_lifted(loki::formalism::FunctionExpressionView element, Builder& builder, Repository& context);

    FunctionTermViewVariant translate_lifted(loki::formalism::FunctionTermView element, Builder& builder, Repository& context);

    urd::index<BinaryOperator<LiftedTag, ::tyr::formalism::BooleanOperatorKind>>
    translate_lifted(loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>> element,
                     Builder& builder,
                     Repository& context);

    urd::index<ConjunctiveCondition<LiftedTag>>
    translate_lifted(loki::formalism::ConditionView element, const urd::flat_vector<urd::index<Variable>>& parameters, Builder& builder, Repository& context);

    NumericEffectViewVariant
    translate_lifted(loki::formalism::EntityView<loki::formalism::Effect<loki::formalism::NumericTag>> element, Builder& builder, Repository& context);

    /// The choices of nature an action of environment E holds: those of E (Choice<LiftedTag, E>); none in a deterministic
    /// one.
    /// A deterministic action holds no choices: nothing for its scope to collect.
    template<EnvironmentTag E>
    struct choice_list_of
    {
        using type = std::monostate;
    };

    template<NatureEnvironment E>
    struct choice_list_of<E>
    {
        using type = urd::flat_vector<Choice<LiftedTag, E>>;
    };

    /// Where an effect of an action of environment E is translated: its action's arity (the leading `parameters` are the
    /// action's, the others are the variables of the choices it is nested in), the conditions of those choices, and where
    /// its choices go (none in a deterministic action: environment_of found none).
    template<EnvironmentTag E>
    struct ChoiceScope
    {
        std::size_t action_arity;
        std::vector<urd::index<ConjunctiveCondition<LiftedTag>>> conditions;
        typename choice_list_of<E>::type* choices;
    };

    /// A durative action's conditional effects at its end whose condition is timed earlier too, as its temporal part
    /// holds them (DurativeAction::timed_effects): each with its parts at the start and over all.
    struct TimedEffects
    {
        urd::flat_vector<urd::index<ConditionalEffect<LiftedTag>>> effects;
        urd::flat_vector<urd::index<ConjunctiveCondition<LiftedTag>>> start_conditions;
        urd::flat_vector<urd::index<ConjunctiveCondition<LiftedTag>>> over_all_conditions;
    };

    /// Where the timed effects of the durative action being translated go (at its end); none elsewhere.
    TimedEffects* m_timed_effects = nullptr;

    /// Translates an effect over `parameters` into flat conditional effects (`output`) and choices of nature
    /// (`scope.choices`), each self-contained: its variables are those of the choices it is nested in and its own, its
    /// condition theirs and its own.
    template<EnvironmentTag E>
    void translate_lifted(loki::formalism::EffectView element,
                          const urd::flat_vector<urd::index<Variable>>& parameters,
                          Builder& builder,
                          Repository& context,
                          urd::flat_vector<urd::index<ConditionalEffect<LiftedTag>>>& output,
                          const ChoiceScope<E>& scope);

    /// An action as the Action<LiftedTag, E> of the environment its effects need (with_environment_of), interned as an
    /// ActionVariant (what its bindings name).
    urd::index<ActionVariant<LiftedTag>> translate_lifted(loki::formalism::ActionView element, Builder& builder, Repository& context);

    template<EnvironmentTag E>
    urd::index<Action<LiftedTag, E>> translate_action(loki::formalism::ActionView element, Builder& builder, Repository& context);

    /// A durative action as the DurativeAction<LiftedTag, E> of the environment its effects need (at every time point):
    /// its start an Action<LiftedTag, E> (its condition, effects and choices at its start); its duration, over-all condition,
    /// end condition, end effects and end choices. Interned as an ActionVariant (what its bindings name).
    urd::index<ActionVariant<LiftedTag>> translate_lifted(loki::formalism::DurativeActionView element, Builder& builder, Repository& context);

    template<EnvironmentTag E>
    urd::index<DurativeAction<LiftedTag, E>> translate_durative_action(loki::formalism::DurativeActionView element, Builder& builder, Repository& context);

    urd::index<Axiom<LiftedTag>> translate_lifted(loki::formalism::AxiomView element, Builder& builder, Repository& context);

    /**
     * Grounded translation
     */

    template<std::ranges::input_range Range, typename Output>
    void translate_grounded(const Range& input, Builder& builder, Repository& context, Output& output)
    {
        if constexpr (std::ranges::sized_range<Range>)
            output.reserve(output.size() + std::ranges::size(input));
        for (auto&& element : input)
            output.emplace_back() = this->translate_grounded(element, builder, context);
    }

    urd::index<Object> translate_grounded(loki::formalism::TermView element, Builder& builder, Repository& context);

    GroundAtomViewVariant translate_grounded(loki::formalism::AtomView element, Builder& builder, Repository& context);

    GroundAtomOrFactViewVariant translate_grounded(loki::formalism::AtomView element, Builder& builder, Repository& context, FDRContext& fdr_context);

    GroundLiteralViewVariant translate_grounded(loki::formalism::LiteralView element, Builder& builder, Repository& context);

    GroundLiteralOrFactViewVariant translate_grounded(loki::formalism::LiteralView element, Builder& builder, Repository& context, FDRContext& fdr_context);

    FunctionExpression<GroundTag> translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::NumberTag>> element,
                                                     Builder& builder,
                                                     Repository& context);

    FunctionExpression<GroundTag> translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::BinaryTag>> element,
                                                     Builder& builder,
                                                     Repository& context);

    FunctionExpression<GroundTag> translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::MultiTag>> element,
                                                     Builder& builder,
                                                     Repository& context);

    FunctionExpression<GroundTag> translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::UnaryTag>> element,
                                                     Builder& builder,
                                                     Repository& context);
    FunctionExpression<GroundTag> translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::DurationTag>> element,
                                                     Builder& builder,
                                                     Repository& context);
    FunctionExpression<GroundTag> translate_grounded(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::IsViolatedTag>> element,
                                                     Builder& builder,
                                                     Repository& context);

    FunctionExpression<GroundTag> translate_grounded(loki::formalism::FunctionExpressionView element, Builder& builder, Repository& context);

    /**
     * Metric translation: a metric's expression (ground), the only one that reads the accumulators and is-violated.
     */

    MetricExpression translate_metric(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::NumberTag>> element, Builder& builder, Repository& context);

    MetricExpression translate_metric(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::BinaryTag>> element, Builder& builder, Repository& context);

    MetricExpression translate_metric(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::MultiTag>> element, Builder& builder, Repository& context);

    MetricExpression translate_metric(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::UnaryTag>> element, Builder& builder, Repository& context);

    MetricExpression translate_metric(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::DurationTag>> element, Builder& builder, Repository& context);

    MetricExpression translate_metric(loki::formalism::EntityView<loki::formalism::FunctionExpression<loki::formalism::IsViolatedTag>> element, Builder& builder, Repository& context);

    MetricExpression translate_metric(loki::formalism::FunctionExpressionView element, Builder& builder, Repository& context);

    GroundFunctionTermViewVariant translate_grounded(loki::formalism::FunctionTermView element, Builder& builder, Repository& context);

    GroundFunctionTermValueViewVariant translate_grounded(loki::formalism::InitialFunctionValueView element, Builder& builder, Repository& context);

    urd::index<BinaryOperator<GroundTag, ::tyr::formalism::BooleanOperatorKind>>
    translate_grounded(loki::formalism::EntityView<loki::formalism::Condition<loki::formalism::NumericConstraintTag>> element,
                       Builder& builder,
                       Repository& context);

    urd::index<ConjunctiveCondition<GroundTag>>
    translate_grounded(loki::formalism::ConditionView element, Builder& builder, Repository& context, FDRContext& fdr_context);

    urd::index<Metric> translate_grounded(loki::formalism::MetricView element, Builder& builder, Repository& context);

    /**
     * PDDL 3: formulas over the state trajectory and preferences. Each goal description in them (a conjunction of literals
     * and numeric constraints: loki lifts its disjunctions and existentials out) is a state formula over the variables in
     * scope: its conjunctive condition, as an action's precondition is.
     */

    /// The preferences of the task being translated, each name once (a name is the preference: is-violated reads it).
    std::vector<urd::index<Preference>> m_preferences;
    std::vector<std::string> m_preference_names;

    /// A goal description's state formula: its conjunctive condition over the variables in scope, read outside any durative
    /// action's time point.
    urd::index<ConjunctiveCondition<LiftedTag>> state_condition(loki::formalism::ConditionView condition, Builder& builder, Repository& context);

    /// A goal description's negation as state formulas: the disjunction of the state formulas of its conjuncts, each
    /// negated (one where it has one conjunct).
    Constraint<LiftedTag> negated_state(loki::formalism::ConditionView condition, Builder& builder, Repository& context);

    /// A preference of `name`, interned, recorded among the task's (m_preferences).
    urd::index<Preference> translate_preference(std::string_view name, Builder& builder, Repository& context);

    /// A formula over the state trajectory. `rest` says which value of its state formulas keeps a formula as it is
    /// (holding, under always): they are then the negations of their negations' state formulas (negated_state), so that
    /// these hold rarely.
    Constraint<LiftedTag> translate_constraint(loki::formalism::ConstraintView element, bool rest, Builder& builder, Repository& context);

    /// Appends each node of a constraint to `out`, a top-level conjunction split into its conjuncts.
    void translate_constraints(loki::formalism::ConstraintView element, Builder& builder, Repository& context, std::vector<Constraint<LiftedTag>>& out);

    /// Appends the preferences of a condition (a precondition's, at the time being translated: m_time; or the goal's,
    /// `at_end`: each (preference name (at end condition))) to `out`, each a PreferenceConstraint<LiftedTag>, under a
    /// forall QuantifiedConstraint for a universal one.
    void translate_preferences(loki::formalism::ConditionView element, bool at_end, Builder& builder, Repository& context, std::vector<Constraint<LiftedTag>>& out);

    /// The task's preferences: those of its domain (its constraints' and its actions'), then its own.
    void collect_preferences(ConstraintView<LiftedTag> constraint);

    /// The outcomes of a task's probabilistic initial effects (PPDDL), each effect's (`choice`) in turn, an outcome that sets
    /// nothing for the mass its outcomes leave; their values computed in the task's initial state.
    std::vector<urd::index<InitialOutcome>> translate_initial_outcomes(const loki::formalism::TaskView& element, Builder& builder, Repository& context);

public:
    LokiToTyrTranslator() = default;

    /// Treats the predicate as fluent although no effect changes it (a timed initial literal of a task does), before
    /// translating a domain.
    void make_fluent(const std::string& predicate) { m_fluent_predicates.insert(predicate); }

    /// Treats the function as fluent although no effect changes it (a probabilistic initial effect of a task does).
    void make_fluent_function(const std::string& function) { m_effect_function_skeletons.insert(function); }

    PlanningDomain translate(const loki::formalism::DomainView& element, std::optional<std::filesystem::path> path = std::nullopt);

    PlanningTask<LiftedTag>
    translate(const loki::formalism::TaskView& element, PlanningDomain domain, std::optional<std::filesystem::path> path = std::nullopt);
};

}

#endif
