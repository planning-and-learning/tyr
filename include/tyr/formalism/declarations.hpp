// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DECLARATIONS_HPP_
#define TYR_FORMALISM_DECLARATIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/duration.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/parameter_position.hpp"

#include <boost/mp11.hpp>
#include <boost/mp11/bind.hpp>
#include <concepts>
#include <memory>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers_decl.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/list.hpp>
#include <urd/elements/out_of_line.hpp>
#include <urd/store_decl.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/builder_decl.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace tyr::formalism
{

/**
 * Tags to distinguish predicates and downstream types
 */

struct StaticTag
{
    static constexpr auto name = "Static";
};

struct FluentTag
{
    static constexpr auto name = "Fluent";
};

struct DerivedTag
{
    static constexpr auto name = "Derived";
};

/// The cost a plan accumulates (total-cost): increased by effects, read by the metric.
struct TotalCostTag
{
    static constexpr auto name = "TotalCost";
};

/// The time a plan takes (total-time, of a temporal domain): its makespan, never written by an effect, read by the metric.
struct TotalTimeTag
{
    static constexpr auto name = "TotalTime";
};

template<typename T>
concept FactKind =
    std::same_as<T, StaticTag> || std::same_as<T, FluentTag> || std::same_as<T, DerivedTag> || std::same_as<T, TotalCostTag> || std::same_as<T, TotalTimeTag>;

/// The fact kinds a numeric effect changes.
template<typename T>
concept NumericEffectFactKind = std::same_as<T, FluentTag> || std::same_as<T, TotalCostTag>;

using StaticFluentTags = boost::mp11::mp_list<StaticTag, FluentTag>;
static_assert(boost::mp11::mp_is_set<StaticFluentTags>::value, "tyr::formalism::StaticFluentTags: each tag once");
using StaticFluentDerivedTags = boost::mp11::mp_list<StaticTag, FluentTag, DerivedTag>;
/// The kinds of functions: static, fluent, and the two accumulators.
using FunctionTags = boost::mp11::mp_list<StaticTag, FluentTag, TotalCostTag, TotalTimeTag>;

/**
 * Tags to dispatch on the relation a rule derives: a predicate binding or a function binding. Keeping
 * them apart in the type system means a rule deriving an atom carries no numeric-effect head, so the
 * numeric expression machinery is absent rather than skipped at runtime.
 */

struct PredicateTag
{
    static constexpr auto name = "Predicate";
};

struct FunctionTag
{
    static constexpr auto name = "Function";
};

template<typename T>
concept RelationKind = std::same_as<T, PredicateTag> || std::same_as<T, FunctionTag>;

using PredicateFunctionTags = boost::mp11::mp_list<PredicateTag, FunctionTag>;

template<typename T>
concept OperatorKind = std::same_as<T, BooleanOperatorKind> || std::same_as<T, ArithmeticOperatorKind>;

/// The name of operator kind O in the names of the operators of that kind (UnaryOperatorGroundArithmetic): the kinds are
/// enums, which hold no name.
template<OperatorKind O>
inline constexpr std::string_view operator_kind_name = std::same_as<O, BooleanOperatorKind> ? std::string_view("Boolean") : std::string_view("Arithmetic");

/// The operator kind of the operators that only occur in arithmetic (unary and multi operators).
template<typename T>
concept ArithmeticOperatorKindOnly = std::same_as<T, ArithmeticOperatorKind>;

/**
 * Formalism tag
 */

struct Variable
{
    static constexpr std::string_view name = "Variable";
    using storage = urd::interned;
};

/// The variables of a scope, by parameter index (parameters_data.hpp).
struct Parameters
{
    static constexpr std::string_view name = "Parameters";
    using storage = urd::interned;
};

using Object = ::ygg::formalism::Object;

/// A term: an object, or a parameter of the enclosing rule or action. Stored as it is, not interned; read through a
/// repository (urd::resolve) as std::variant<ObjectView, ParameterPosition>; printed as the alternative it
/// holds (yggdrasil/formatting/cista_formatters.hpp, included by the formatters).
using Term = urd::flat_variant<urd::index<Object>, ParameterPosition>;
using TermList = urd::Store<urd::sequence<Term>, urd::flat>;

template<FactKind T>
struct Predicate
{
    static constexpr std::string_view name = urd::joined_name<"Predicate", T::name>;
    using storage = urd::interned;
};

template<FactKind T>
struct Function
{
    static constexpr std::string_view name = urd::joined_name<"Function", T::name>;
    using storage = urd::interned;
};

/**
 * Records shared by datalog and planning.
 */

template<TaskKind T, OperatorKind O>
struct UnaryOperator
{
    static constexpr std::string_view name = urd::joined_name<"UnaryOperator", T::name, ::tyr::formalism::operator_kind_name<O>>;
    using storage = urd::interned;
};

template<TaskKind T, OperatorKind O>
struct BinaryOperator
{
    static constexpr std::string_view name = urd::joined_name<"BinaryOperator", T::name, ::tyr::formalism::operator_kind_name<O>>;
    using storage = urd::interned;
};

template<TaskKind T, OperatorKind O>
struct MultiOperator
{
    static constexpr std::string_view name = urd::joined_name<"MultiOperator", T::name, ::tyr::formalism::operator_kind_name<O>>;
    using storage = urd::interned;
};

template<TaskKind T, FactKind F>
struct Atom
{
    static constexpr std::string_view name = urd::joined_name<"Atom", T::name, F::name>;
    using storage = urd::interned;
};

template<TaskKind T, FactKind F>
struct Literal
{
    static constexpr std::string_view name = urd::joined_name<"Literal", T::name, F::name>;
};

/// A conjunctive condition: its variables (lifted), literals and numeric constraints. Its lifted form is shared by
/// datalog (a lifted rule's body) and planning; its ground form is planning's (fluent facts as FDR facts), datalog's
/// ground rules have a RuleBody.
template<TaskKind T>
struct ConjunctiveCondition
{
    static constexpr std::string_view name = urd::joined_name<"ConjunctiveCondition", T::name>;
    using storage = urd::interned;
};

template<TaskKind T, FactKind F>
struct FunctionTerm
{
    static constexpr std::string_view name = urd::joined_name<"FunctionTerm", T::name, F::name>;
    using storage = urd::interned;
};

template<TaskKind T, FactKind F>
    requires std::same_as<T, GroundTag>
struct FunctionTermValue
{
    static constexpr std::string_view name = urd::joined_name<"FunctionTermValue", T::name, F::name>;
    using storage = urd::interned;
};

template<TaskKind T, FactKind F>
    requires std::same_as<F, FluentTag> || std::same_as<F, TotalCostTag>
struct NumericEffect
{
    static constexpr std::string_view name = urd::joined_name<"NumericEffect", T::name, F::name>;
    using storage = urd::interned;
};

/// A function expression of an action, an axiom or a goal: a number, an arithmetic operator, a static or fluent function
/// term, or ?duration. Stored as it is, not interned; read through a repository as its namespace's FunctionExpressionView.
template<TaskKind T>
using FunctionExpression = urd::flat_variant<ygg::float_t,
                                             urd::index<UnaryOperator<T, ArithmeticOperatorKind>>,
                                             urd::index<BinaryOperator<T, ArithmeticOperatorKind>>,
                                             urd::index<MultiOperator<T, ArithmeticOperatorKind>>,
                                             urd::index<FunctionTerm<T, StaticTag>>,
                                             urd::index<FunctionTerm<T, FluentTag>>,
                                             Duration>;
template<TaskKind T>
using FunctionExpressionList = urd::Store<urd::sequence<FunctionExpression<T>>, urd::flat>;

/// The arithmetic operators of a metric's expression, as UnaryOperator, BinaryOperator and MultiOperator are an action's:
/// their operands are metric expressions.
struct MetricUnaryOperator
{
    static constexpr std::string_view name = "MetricUnaryOperator";
    using storage = urd::interned;
};

struct MetricBinaryOperator
{
    static constexpr std::string_view name = "MetricBinaryOperator";
    using storage = urd::interned;
};

struct MetricMultiOperator
{
    static constexpr std::string_view name = "MetricMultiOperator";
    using storage = urd::interned;
};

/// A metric's expression (ground): a number, an arithmetic operator of its own, a static or fluent function term, or an
/// accumulator's term (total-cost, total-time). Only a metric reads the accumulators. Stored as it is, not interned; read through a repository as a
/// MetricExpressionView.
using MetricExpression = urd::flat_variant<ygg::float_t,
                                           urd::index<MetricUnaryOperator>,
                                           urd::index<MetricBinaryOperator>,
                                           urd::index<MetricMultiOperator>,
                                           urd::index<FunctionTerm<GroundTag, StaticTag>>,
                                           urd::index<FunctionTerm<GroundTag, FluentTag>>,
                                           urd::index<FunctionTerm<GroundTag, TotalCostTag>>,
                                           urd::index<FunctionTerm<GroundTag, TotalTimeTag>>>;
using MetricExpressionList = urd::Store<urd::sequence<MetricExpression>, urd::flat>;

struct PositiveTag
{
};

struct NegativeTag
{
};

template<typename T>
concept PolarityKind = std::same_as<T, PositiveTag> || std::same_as<T, NegativeTag>;

using PositiveNegativeTags = boost::mp11::mp_list<PositiveTag, NegativeTag>;

/// The pointer to the member that Tag selects: Tag's position in Tags (a boost::mp11 list, each tag once) picks one of Members, one per
/// tag.
template<typename Tags, typename Tag, auto... Members>
    requires(boost::mp11::mp_is_set<Tags>::value && boost::mp11::mp_set_contains<Tags, Tag>::value && boost::mp11::mp_size<Tags>::value == sizeof...(Members))
inline constexpr auto tagged_member_pointer = std::get<boost::mp11::mp_find<Tags, Tag>::value>(std::tuple(Members...));

/// The member of self that Tag selects (see tagged_member_pointer).
template<typename Tags, typename Tag, auto... Members, typename Self>
constexpr auto& tagged_member(Self& self) noexcept
{ return self.*tagged_member_pointer<Tags, Tag, Members...>; }

}

namespace tyr::formalism
{

/**
 * The records of planning and of Datalog: declared with the shared ones, since the one repository holds them all (its
 * type list below). Their data, builders and views live in formalism/planning/ and formalism/datalog/.
 */

using urd::List;

template<TaskKind T>
struct ConditionalEffect
{
    static constexpr std::string_view name = urd::joined_name<"ConditionalEffect", T::name>;
    using storage = urd::interned;
};

template<TaskKind T>
struct ConjunctiveEffect
{
    static constexpr std::string_view name = urd::joined_name<"ConjunctiveEffect", T::name>;
    using storage = urd::interned;
};

/// One outcome of a choice of nature in environment E: the flat conditional effects that happen when nature picks it,
/// and the choices of E nested in it.
template<TaskKind T, NatureEnvironment E>
struct Outcome
{
    static constexpr std::string_view name = urd::joined_name<"Outcome", T::name, E::name>;
    using storage = urd::interned;
};

/// The environments with oneofs: a nondeterministic one, and the general one (whose outcomes nest both kinds of choice).
template<typename E>
concept OneOfEnvironment = std::same_as<E, NondeterministicTag> || std::same_as<E, GeneralTag>;

/// A oneof under its forall variables and when condition: when it fires, for each binding of its variables, nature picks
/// one of its outcomes (Outcome<T, E>).
template<TaskKind T, OneOfEnvironment E>
struct OneOfEffect
{
    static constexpr std::string_view name = urd::joined_name<"OneOfEffect", T::name, E::name>;
    using storage = urd::interned;
};

/// A probabilistic effect under its forall variables and when condition: when it fires, for each binding of its
/// variables, nature picks one of its outcomes (Outcome<T, E>) by its probability.
template<TaskKind T, ChanceEnvironment E>
struct ProbabilisticEffect
{
    static constexpr std::string_view name = urd::joined_name<"ProbabilisticEffect", T::name, E::name>;
    using storage = urd::interned;
};

/// A choice of the general environment: a oneof or a probabilistic effect, held in place (no record of its own).
template<TaskKind T>
using ChoiceVariant = urd::index_variant<boost::mp11::mp_list<OneOfEffect<T, GeneralTag>, ProbabilisticEffect<T, GeneralTag>>>;

/// The choices an action, outcome or durative action of environment E holds: its oneofs (nondeterministic), its
/// probabilistic effects (probabilistic), or either (general: ChoiceVariant).
template<TaskKind T, NatureEnvironment E>
struct choice_of;

template<TaskKind T>
struct choice_of<T, NondeterministicTag>
{
    using type = urd::index<OneOfEffect<T, NondeterministicTag>>;
};

template<TaskKind T>
struct choice_of<T, ProbabilisticTag>
{
    using type = urd::index<ProbabilisticEffect<T, ProbabilisticTag>>;
};

template<TaskKind T>
struct choice_of<T, GeneralTag>
{
    using type = ChoiceVariant<T>;
};

template<TaskKind T, NatureEnvironment E>
using Choice = typename choice_of<T, E>::type;

/// The timed initial literals (PDDL 2.2) of one time: the fluent facts (FDR) made true and false then.
struct TimedLiteral
{
    static constexpr std::string_view name = "TimedLiteral";
    using storage = urd::interned;
};

/// One outcome of a probabilistic initial effect (PPDDL): the fluent literals and values it sets in the initial state,
/// with its probability.
struct InitialOutcome
{
    static constexpr std::string_view name = "InitialOutcome";
    using storage = urd::interned;
};

/// A durative action whose effects need environment E: its start (an Action<T, E>), its duration, over-all condition,
/// end condition, end effects and end choices.
template<TaskKind T, EnvironmentTag E>
struct DurativeAction
{
    static constexpr std::string_view name = urd::joined_name<"DurativeAction", T::name, E::name>;
    using storage = urd::interned;
};

/// An action whose effects need environment E: a deterministic one has none of nature's choices, the others the choices
/// of E (Choice<T, E>).
template<TaskKind T, EnvironmentTag E>
struct Action
{
    static constexpr std::string_view name = urd::joined_name<"Action", T::name, E::name>;
    using storage = urd::interned;
};

/// An action or a durative action of any environment, interned: what an action binding binds (its rows) and a label
/// names. Visiting it tells both its environment and whether a transition by it applies (an Action) or starts (a
/// DurativeAction).
template<TaskKind T>
struct ActionVariant
{
    static constexpr std::string_view name = urd::joined_name<"ActionVariant", T::name>;
    using storage = urd::interned;
};

using EnvironmentTags = boost::mp11::mp_list<DeterministicTag, NondeterministicTag, ProbabilisticTag, GeneralTag>;
using NatureEnvironmentTags = boost::mp11::mp_list<NondeterministicTag, ProbabilisticTag, GeneralTag>;

template<TaskKind T>
using ActionTypes = boost::mp11::mp_transform_q<boost::mp11::mp_bind_front<Action, T>, EnvironmentTags>;
template<TaskKind T>
using DurativeActionTypes = boost::mp11::mp_transform_q<boost::mp11::mp_bind_front<DurativeAction, T>, EnvironmentTags>;
template<TaskKind T>
using OutcomeTypes = boost::mp11::mp_transform_q<boost::mp11::mp_bind_front<Outcome, T>, NatureEnvironmentTags>;
template<TaskKind T>
using ChoiceTypes = boost::mp11::
    mp_list<OneOfEffect<T, NondeterministicTag>, OneOfEffect<T, GeneralTag>, ProbabilisticEffect<T, ProbabilisticTag>, ProbabilisticEffect<T, GeneralTag>>;

/// An action or a durative action of any environment, held in place (what an ActionVariant holds).
template<TaskKind T>
using ActionIndexVariant = urd::index_variant<boost::mp11::mp_append<ActionTypes<T>, DurativeActionTypes<T>>>;

template<TaskKind T>
struct Axiom
{
    static constexpr std::string_view name = urd::joined_name<"Axiom", T::name>;
    using storage = urd::interned;
};

struct Metric
{
    static constexpr std::string_view name = "Metric";
    using storage = urd::interned;
};

template<TaskKind T>
struct Task
{
    static constexpr std::string_view name = urd::joined_name<"Task", T::name>;
    using storage = urd::interned;
};

struct Domain
{
    static constexpr std::string_view name = "Domain";
    using storage = urd::interned;
};

template<FactKind T>
struct FDRVariable
{
    static constexpr std::string_view name = urd::joined_name<"FDRVariable", T::name>;
    using storage = urd::interned;
};

struct Invariant
{
    static constexpr std::string_view name = "Invariant";
    using storage = urd::interned;
};

template<FactKind T>
struct FDRFact
{
    static constexpr std::string_view name = urd::joined_name<"FDRFact", T::name>;
};

/// The bounds a durative action puts on its duration at one of its two instants (its start's or its end's), held in place
/// by its DurativeAction: lower and upper bounds, the strict ones (of < and >) apart.
template<TaskKind T>
struct DurationBounds
{
    static constexpr std::string_view name = urd::joined_name<"DurationBounds", T::name>;
};

/// A conditional effect of a durative action at its end whose condition is timed earlier too (PDDL 2.1's
/// (when (at start c) (at end e)), and over all), held in place by its DurativeAction: its parts at its start and over all,
/// and the effect, whose condition is the part at its end.
template<TaskKind T>
struct TimedEffect
{
    static constexpr std::string_view name = urd::joined_name<"TimedEffect", T::name>;
};

/// The body of a ground rule (and a program's goal): its static, fluent and derived literals and numeric constraints. A
/// lifted rule's body is the shared formalism::ConjunctiveCondition<LiftedTag>.
template<TaskKind T>
    requires std::same_as<T, GroundTag>
struct RuleBody
{
    static constexpr std::string_view name = urd::joined_name<"RuleBody", T::name>;
    using storage = urd::interned;
};

/// The edge cost of a rule: a constant, plus the values of static function terms in the rule's binding.
template<TaskKind T>
struct RuleCost
{
    static constexpr std::string_view name = urd::joined_name<"RuleCost", T::name>;
    using storage = urd::interned;
};

/// A rule: its heads, fluent atoms, are derived from one instantiation of its body.
template<TaskKind T>
struct Rule
{
    static constexpr std::string_view name = urd::joined_name<"Rule", T::name>;
    using storage = urd::interned;
};

template<TaskKind T>
struct Program
{
    static constexpr std::string_view name = urd::joined_name<"Program", T::name>;
    using storage = urd::interned;
};

/**
 * The repository
 */

using CoreTypes = boost::mp11::mp_list<Variable, Parameters, Object>;
using PredicateTypes = boost::mp11::mp_transform<Predicate, StaticFluentDerivedTags>;
template<TaskKind T>
using AtomTypes = boost::mp11::mp_list<Atom<T, StaticTag>, Atom<T, FluentTag>, Atom<T, DerivedTag>>;
template<TaskKind T>
using LiteralTypes = boost::mp11::mp_list<Literal<T, StaticTag>, Literal<T, FluentTag>, Literal<T, DerivedTag>>;
using FunctionTypes = boost::mp11::mp_transform<Function, FunctionTags>;
template<TaskKind T>
using FunctionTermTypes =
    boost::mp11::mp_list<FunctionTerm<T, StaticTag>, FunctionTerm<T, FluentTag>, FunctionTerm<T, TotalCostTag>, FunctionTerm<T, TotalTimeTag>>;
template<TaskKind T>
using FunctionTermValueTypes = boost::mp11::mp_list<FunctionTermValue<T, StaticTag>, FunctionTermValue<T, FluentTag>, FunctionTermValue<T, TotalCostTag>>;
using FDRVariableTypes = boost::mp11::mp_transform<FDRVariable, boost::mp11::mp_list<FluentTag>>;
using InvariantTypes = boost::mp11::mp_list<Invariant>;
template<TaskKind T>
using ArithmeticExpressionTypes =
    boost::mp11::mp_list<UnaryOperator<T, ArithmeticOperatorKind>, BinaryOperator<T, ArithmeticOperatorKind>, MultiOperator<T, ArithmeticOperatorKind>>;
template<TaskKind T>
using BooleanExpressionTypes = boost::mp11::mp_list<BinaryOperator<T, BooleanOperatorKind>>;

using MetricExpressionTypes = boost::mp11::mp_list<MetricUnaryOperator, MetricBinaryOperator, MetricMultiOperator>;

using ExpressionTypes = boost::mp11::mp_append<ArithmeticExpressionTypes<LiftedTag>,
                                               BooleanExpressionTypes<LiftedTag>,
                                               ArithmeticExpressionTypes<GroundTag>,
                                               BooleanExpressionTypes<GroundTag>,
                                               MetricExpressionTypes>;

template<TaskKind T>
using NumericEffectTypes = boost::mp11::mp_list<NumericEffect<T, FluentTag>, NumericEffect<T, TotalCostTag>>;

using EffectTypes = boost::mp11::mp_append<NumericEffectTypes<LiftedTag>, NumericEffectTypes<GroundTag>>;
using OperatorEffectTypes = boost::mp11::mp_append<NumericEffectTypes<LiftedTag>, NumericEffectTypes<GroundTag>>;
template<TaskKind T>
using LiteralListTypes = boost::mp11::mp_list<List<Literal<T, StaticTag>>, List<Literal<T, FluentTag>>, List<Literal<T, DerivedTag>>>;
/// The lists of conditions and effects: a ground condition's and effect's fluent part are FDR facts.
using ListTypes = boost::mp11::mp_append<LiteralListTypes<LiftedTag>,
                                         boost::mp11::mp_list<List<Literal<GroundTag, StaticTag>>,
                                                              List<Literal<GroundTag, DerivedTag>>,
                                                              List<FDRFact<FluentTag>>,
                                                              List<BinaryOperator<LiftedTag, BooleanOperatorKind>>,
                                                              List<BinaryOperator<GroundTag, BooleanOperatorKind>>,
                                                              List<NumericEffect<LiftedTag, FluentTag>>,
                                                              List<NumericEffect<GroundTag, FluentTag>>>>;
using ControlTypes = boost::mp11::mp_list<ConditionalEffect<LiftedTag>,
                                          ConditionalEffect<GroundTag>,
                                          ConjunctiveEffect<LiftedTag>,
                                          ConjunctiveEffect<GroundTag>,
                                          TimedLiteral,
                                          InitialOutcome,
                                          ActionVariant<LiftedTag>,
                                          ActionVariant<GroundTag>,
                                          Axiom<LiftedTag>,
                                          Axiom<GroundTag>>;
/// The records of the actions of every environment and their parts.
using EnvironmentActionTypes = boost::mp11::mp_append<OutcomeTypes<LiftedTag>,
                                                      OutcomeTypes<GroundTag>,
                                                      ChoiceTypes<LiftedTag>,
                                                      ChoiceTypes<GroundTag>,
                                                      DurativeActionTypes<LiftedTag>,
                                                      DurativeActionTypes<GroundTag>,
                                                      ActionTypes<LiftedTag>,
                                                      ActionTypes<GroundTag>>;
using StructureTypes = boost::mp11::mp_list<ActionVariant<LiftedTag>, Axiom<LiftedTag>>;
using ProblemTypes = boost::mp11::mp_list<Metric, Domain, Task<LiftedTag>, Task<GroundTag>>;
using ConditionTypes = boost::mp11::mp_list<ConjunctiveCondition<LiftedTag>, ConjunctiveCondition<GroundTag>>;
/// The Datalog programs made from a task: rules over its records (a lifted rule's body is a shared condition), the
/// ground rules' bodies and the programs.
using DatalogTypes = boost::mp11::
    mp_list<RuleCost<LiftedTag>, RuleCost<GroundTag>, Rule<LiftedTag>, RuleBody<GroundTag>, Rule<GroundTag>, Program<LiftedTag>, Program<GroundTag>>;

using SymbolRepositoryTypes = boost::mp11::mp_append<CoreTypes,
                                                     PredicateTypes,
                                                     AtomTypes<LiftedTag>,
                                                     AtomTypes<GroundTag>,
                                                     FunctionTypes,
                                                     FunctionTermTypes<LiftedTag>,
                                                     FunctionTermTypes<GroundTag>,
                                                     FunctionTermValueTypes<GroundTag>,
                                                     ExpressionTypes,
                                                     OperatorEffectTypes,
                                                     ControlTypes,
                                                     EnvironmentActionTypes,
                                                     ProblemTypes,
                                                     FDRVariableTypes,
                                                     InvariantTypes,
                                                     ConditionTypes,
                                                     DatalogTypes,
                                                     ListTypes>;

using RelationRepositoryTypes = boost::mp11::mp_append<PredicateTypes, FunctionTypes, StructureTypes, boost::mp11::mp_list<Rule<LiftedTag>>>;
using BuilderTypes = boost::mp11::mp_append<SymbolRepositoryTypes, boost::mp11::mp_transform<ygg::Row, RelationRepositoryTypes>>;

/// Its symbols and relations, named by what they hold (yggdrasil's Symbols and Relations), not by their stores, and by
/// classes of their own: a call with a repository argument then never instantiates the stores
/// (yggdrasil/formalism/declarations.hpp), and the names of everything over a Repository spell these, not every one of
/// its types (brokkr's template rule T20).
struct Symbols : boost::mp11::mp_apply<::ygg::formalism::ConcurrentSymbols, SymbolRepositoryTypes>
{
};

struct Relations : boost::mp11::mp_apply<::ygg::formalism::ConcurrentRelations, RelationRepositoryTypes>
{
};

using Repository = ::ygg::formalism::Repository<Symbols, Relations>;

/// The pools of a writer's builders and scratch records, interned into a Repository (Repository::insert).
/// Its builder types under a name of their own (yggdrasil's NamesList), as its Symbols and Relations.
struct Builders : boost::mp11::mp_apply<ygg::formalism::Builders, BuilderTypes>
{
};

using Builder = ygg::formalism::BasicBuilderStorage<Repository, Builders>;
using RepositoryPtr = std::shared_ptr<Repository>;

/**
 * Declaration-only view aliases of the shared records (planning's in planning/declarations.hpp, Datalog's in
 * datalog/declarations.hpp).
 *
 * Include repository.hpp before constructing, storing, or accessing views.
 */

template<TaskKind T, FactKind F>
using AtomView = urd::index_view<Atom<T, F>, Repository>;
template<TaskKind T, FactKind F>
using AtomListView = urd::resolved_range<urd::Store<urd::sequence<urd::index<Atom<T, F>>>, urd::flat>, Repository>;
template<TaskKind T, FactKind F>
using AtomViewList = urd::Store<urd::sequence<AtomView<T, F>>>;

template<TaskKind T, OperatorKind O>
using BinaryOperatorView = urd::index_view<BinaryOperator<T, O>, Repository>;

template<FactKind T>
using PredicateRowView = ygg::RowView<Predicate<T>, Repository>;
template<FactKind T>
using FunctionRowView = ygg::RowView<Function<T>, Repository>;
template<FactKind F>
using PredicateRowKey = urd::key<Predicate<F>, ygg::Row<Predicate<F>>>;
template<FactKind F>
using FunctionRowKey = urd::key<Function<F>, ygg::Row<Function<F>>>;
/// Predicate rows read from a sequence of their indices.
template<FactKind F>
using PredicateRowsView = ygg::RowsView<Predicate<F>, urd::Store<urd::sequence<urd::index<ygg::Row<Predicate<F>>>>>, Repository>;

template<TaskKind T>
using BooleanOperatorView = urd::index_view<BinaryOperator<T, ::tyr::formalism::BooleanOperatorKind>, Repository>;

template<TaskKind T>
using BooleanOperatorListView =
    urd::resolved_range<urd::Store<urd::sequence<urd::index<BinaryOperator<T, ::tyr::formalism::BooleanOperatorKind>>>, urd::flat>, Repository>;
template<TaskKind T>
using BooleanOperatorViewList = urd::Store<urd::sequence<BooleanOperatorView<T>>>;

template<TaskKind T>
using ConjunctiveConditionView = urd::index_view<ConjunctiveCondition<T>, Repository>;

template<TaskKind T, FactKind F>
using FunctionTermView = urd::index_view<FunctionTerm<T, F>, Repository>;
template<TaskKind T, FactKind F>
using FunctionTermListView = urd::resolved_range<urd::Store<urd::sequence<urd::index<FunctionTerm<T, F>>>, urd::flat>, Repository>;

template<FactKind T>
using FunctionView = urd::index_view<Function<T>, Repository>;
template<FactKind T>
using FunctionListView = urd::resolved_range<urd::Store<urd::sequence<urd::index<Function<T>>>, urd::flat>, Repository>;
template<FactKind T>
using FunctionViewList = urd::Store<urd::sequence<FunctionView<T>>>;

template<TaskKind T, FactKind F>
using FunctionTermValueView = urd::index_view<FunctionTermValue<T, F>, Repository>;
template<TaskKind T, FactKind F>
using FunctionTermValueListView = urd::resolved_range<urd::Store<urd::sequence<urd::index<FunctionTermValue<T, F>>>, urd::flat>, Repository>;
template<TaskKind T, FactKind F>
using FunctionTermValueViewList = urd::Store<urd::sequence<FunctionTermValueView<T, F>>>;

template<TaskKind T, FactKind F>
using FunctionTermViewValuePair = std::pair<urd::index_view<FunctionTerm<T, F>, Repository>, ygg::float_t>;
template<TaskKind T, FactKind F>
using LiteralView = urd::owning_view<Literal<T, F>, Repository>;
template<TaskKind T, FactKind F>
using LiteralListView = urd::resolved_range<urd::Store<urd::sequence<urd::data<Literal<T, F>>>, urd::flat>, Repository>;
template<TaskKind T, FactKind F>
using LiteralViewList = urd::Store<urd::sequence<LiteralView<T, F>>>;

template<TaskKind T, OperatorKind O>
using MultiOperatorView = urd::index_view<MultiOperator<T, O>, Repository>;

template<TaskKind T, FactKind F>
using NumericEffectOperatorView = urd::index_view<NumericEffect<T, F>, Repository>;
template<TaskKind T, FactKind F>
using NumericEffectOperatorListView = urd::resolved_range<urd::Store<urd::sequence<urd::index<NumericEffect<T, F>>>, urd::flat>, Repository>;
template<TaskKind T, FactKind F>
using NumericEffectOperatorViewList = urd::Store<urd::sequence<NumericEffectOperatorView<T, F>>>;

template<TaskKind T, FactKind F>
using NumericEffectView = urd::index_view<NumericEffect<T, F>, Repository>;

using ObjectView = urd::index_view<Object, Repository>;
using ObjectViewList = urd::Store<urd::sequence<ObjectView>>;

template<FactKind T>
using PredicateView = urd::index_view<Predicate<T>, Repository>;
template<FactKind T>
using PredicateListView = urd::resolved_range<urd::Store<urd::sequence<urd::index<Predicate<T>>>, urd::flat>, Repository>;
template<FactKind T>
using PredicateViewList = urd::Store<urd::sequence<PredicateView<T>>>;

/// A term read through the repository: its object's view, or the parameter (formalism/declarations.hpp).
using TermView = std::variant<ObjectView, ParameterPosition>;
using TermListView = urd::resolved_range<TermList, Repository>;
using TermViewList = urd::Store<urd::sequence<TermView>>;

template<TaskKind T, OperatorKind O>
using UnaryOperatorView = urd::index_view<UnaryOperator<T, O>, Repository>;

using VariableView = urd::index_view<Variable, Repository>;
using ParametersView = urd::index_view<Parameters, Repository>;
using VariableViewList = urd::Store<urd::sequence<VariableView>>;

/// A function expression read through the repository: the number, ?duration, or the view of the record, it holds.
template<TaskKind T>
using FunctionExpressionView = std::variant<ygg::float_t,
                                            UnaryOperatorView<T, ArithmeticOperatorKind>,
                                            BinaryOperatorView<T, ArithmeticOperatorKind>,
                                            MultiOperatorView<T, ArithmeticOperatorKind>,
                                            FunctionTermView<T, StaticTag>,
                                            FunctionTermView<T, FluentTag>,
                                            Duration>;

using MetricUnaryOperatorView = urd::index_view<MetricUnaryOperator, Repository>;
using MetricBinaryOperatorView = urd::index_view<MetricBinaryOperator, Repository>;
using MetricMultiOperatorView = urd::index_view<MetricMultiOperator, Repository>;

/// A metric's expression read through the repository: the number, or the view of the record, it holds.
using MetricExpressionView = std::variant<ygg::float_t,
                                          MetricUnaryOperatorView,
                                          MetricBinaryOperatorView,
                                          MetricMultiOperatorView,
                                          FunctionTermView<GroundTag, StaticTag>,
                                          FunctionTermView<GroundTag, FluentTag>,
                                          FunctionTermView<GroundTag, TotalCostTag>,
                                          FunctionTermView<GroundTag, TotalTimeTag>>;

class VariableDependencyGraph;

}

/// The repository's builders, of its kinds, are written (as are their views), compared and hashed out of line, in
/// src/formalism/formatter.cpp: a source writing or comparing a record calls them instead of compiling them for every
/// record below it (urd/elements/out_of_line.hpp).
template<>
struct urd::out_of_line<tyr::formalism::Repository>
{
    using kinds = tyr::formalism::BuilderTypes;
};

#endif
