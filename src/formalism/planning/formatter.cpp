// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/formatter.hpp"

#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <limits>
#include <string>
#include <string_view>
#include <urd/format.hpp>
#include <utility>
#include <variant>
#include <vector>
#include <yggdrasil/formalism/formatter.hpp>
#include <yggdrasil/formatting/cista_formatters.hpp>

// What each record of the planning formalism is in PDDL (the shared records' in src/formalism/formatter.cpp). A list is
// written as its elements, each after a space, so that an empty one leaves its parentheses closed: (and), (p).

namespace tf = tyr::formalism;
using tyr::GroundTag;
using tyr::LiftedTag;

template<tyr::TaskKind T>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::ConjunctiveEffect<T>, tf::Repository>>::format(const urd::index_view<tf::ConjunctiveEffect<T>, tf::Repository>& value,
                                                                                  fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "(and");
    if constexpr (std::same_as<T, LiftedTag>)
    {
        for (auto literal : value.literals())
            out = fmt::format_to(out, " {}", literal);
    }
    else
    {
        for (auto fact : value.add_facts())
            out = fmt::format_to(out, " {}", fact);
        for (auto fact : value.del_facts())
        {
            if (const auto atom = fact.atom(); atom.has_value())
                out = fmt::format_to(out, " (not {})", atom.value());
        }
    }
    for (auto effect : value.numeric_effects())
        out = fmt::format_to(out, " {}", effect);
    if (const auto effect = value.total_cost_effect(); effect.has_value())
        out = fmt::format_to(out, " {}", effect.value());
    return fmt::format_to(out, ")");
}

namespace
{
/// Writes each choice of `choices` after a space: a oneof, a probabilistic effect, or the one a ChoiceVariant holds.
template<typename Choices>
fmt::format_context::iterator format_choices(fmt::format_context::iterator out, const Choices& choices)
{
    for (const auto choice : choices)
        out = urd::visit_view(choice, [&](auto view) { return fmt::format_to(out, " {}", view); });
    return out;
}

/// A choice of nature: (forall (variables) (when condition (keyword [p] outcome...))), the probabilities where it has them,
/// without the forall or the when it does not need.
template<tyr::TaskKind T, bool Probabilistic, typename Choice>
fmt::format_context::iterator format_choice(fmt::format_context::iterator out, const Choice& value)
{
    const auto outcomes = value.outcomes();
    auto choice = std::string(Probabilistic ? "(probabilistic" : "(oneof");
    for (std::size_t i = 0; i < outcomes.size(); ++i)
    {
        if constexpr (Probabilistic)
            choice += fmt::format(" {}", value.probabilities()[static_cast<std::ptrdiff_t>(i)]);
        choice += fmt::format(" {}", outcomes[static_cast<std::ptrdiff_t>(i)]);
    }
    choice += ")";

    // Without variables of its own, a choice needs no forall; without a condition, no when.
    const auto condition = value.condition();
    auto unconditional = condition.static_literals().empty() && condition.derived_literals().empty() && condition.numeric_constraints().empty();
    if constexpr (std::same_as<T, LiftedTag>)
        unconditional = unconditional && condition.fluent_literals().empty();
    else
        unconditional = unconditional && condition.positive_facts().empty() && condition.negative_facts().empty();

    auto quantified = false;
    if constexpr (std::same_as<T, LiftedTag>)
    {
        quantified = !value.variables().empty();
        if (quantified)
            out = fmt::format_to(out, "(forall ({}) ", fmt::join(value.variables(), " "));
    }
    if (unconditional)
        out = fmt::format_to(out, "{}", choice);
    else
        out = fmt::format_to(out, "(when {} {})", condition, choice);
    if (quantified)
        out = fmt::format_to(out, ")");
    return out;
}
}

template<tyr::TaskKind T, tyr::NatureEnvironment E>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::Outcome<T, E>, tf::Repository>>::format(const urd::index_view<tf::Outcome<T, E>, tf::Repository>& value,
                                                                           fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "(and");
    for (const auto effect : value.effects())
        out = fmt::format_to(out, " {}", effect);
    out = format_choices(out, value.choices());
    return fmt::format_to(out, ")");
}

template<tyr::TaskKind T, tf::OneOfEnvironment E>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::OneOfEffect<T, E>, tf::Repository>>::format(const urd::index_view<tf::OneOfEffect<T, E>, tf::Repository>& value,
                                                                               fmt::format_context& context) const
{ return format_choice<T, false>(context.out(), value); }

template<tyr::TaskKind T, tyr::ChanceEnvironment E>
fmt::format_context::iterator fmt::formatter<urd::index_view<tf::ProbabilisticEffect<T, E>, tf::Repository>>::format(
    const urd::index_view<tf::ProbabilisticEffect<T, E>, tf::Repository>& value,
    fmt::format_context& context) const
{ return format_choice<T, true>(context.out(), value); }

template<tyr::TaskKind T>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::ConditionalEffect<T>, tf::Repository>>::format(const urd::index_view<tf::ConditionalEffect<T>, tf::Repository>& value,
                                                                                  fmt::format_context& context) const
{
    // Without variables of its own, a conditional effect needs no forall; without a condition, no when.
    const auto condition = value.condition();
    auto unconditional = condition.static_literals().empty() && condition.derived_literals().empty() && condition.numeric_constraints().empty();
    if constexpr (std::same_as<T, LiftedTag>)
        unconditional = unconditional && condition.fluent_literals().empty();
    else
        unconditional = unconditional && condition.positive_facts().empty() && condition.negative_facts().empty();

    auto out = context.out();
    if constexpr (std::same_as<T, LiftedTag>)
    {
        if (!value.variables().empty())
            out = fmt::format_to(out, "(forall ({}) ", fmt::join(value.variables(), " "));
        if (unconditional)
            out = fmt::format_to(out, "{}", value.effect());
        else
            out = fmt::format_to(out, "(when {} {})", condition, value.effect());
        if (!value.variables().empty())
            out = fmt::format_to(out, ")");
    }
    else
    {
        if (unconditional)
            out = fmt::format_to(out, "{}", value.effect());
        else
            out = fmt::format_to(out, "(when {} {})", condition, value.effect());
    }
    return out;
}

namespace
{
/// An action's effect: its effects and its choices, in an and unless there is exactly one.
template<tyr::TaskKind T, tyr::EnvironmentTag E>
fmt::format_context::iterator format_action_effect(fmt::format_context::iterator out, const urd::index_view<tf::Action<T, E>, tf::Repository>& value)
{
    const auto effects = value.effects();
    if constexpr (tyr::NatureEnvironment<E>)
    {
        const auto choices = value.choices();
        if (effects.size() + choices.size() == 1)
        {
            if (effects.empty())
                return urd::visit_view(choices[0], [&](auto choice) { return fmt::format_to(out, "{}", choice); });
            return fmt::format_to(out, "{}", effects[0]);
        }
        out = fmt::format_to(out, "(and");
        for (const auto effect : effects)
            out = fmt::format_to(out, " {}", effect);
        out = format_choices(out, choices);
        return fmt::format_to(out, ")");
    }
    else
    {
        if (effects.size() == 1)
            return fmt::format_to(out, "{}", effects[0]);
        out = fmt::format_to(out, "(and");
        for (const auto effect : effects)
            out = fmt::format_to(out, " {}", effect);
        return fmt::format_to(out, ")");
    }
}
}

template<tyr::TaskKind T, tyr::EnvironmentTag E>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::Action<T, E>, tf::Repository>>::format(const urd::index_view<tf::Action<T, E>, tf::Repository>& value,
                                                                          fmt::format_context& context) const
{
    auto out = context.out();
    if constexpr (std::same_as<T, LiftedTag>)
    {
        out = fmt::format_to(out, "(:action {} :parameters ({}) :precondition {} :effect ", value.name(), fmt::join(value.variables(), " "), value.condition());
        out = format_action_effect(out, value);
    }
    else
    {
        // A ground action is named after its binding: its action's name and its objects, joined by -.
        const auto row = value.row();
        out = fmt::format_to(out, "(:action {}", row.relation().name());
        for (auto object : row.template resolve<tf::Object>())
            out = fmt::format_to(out, "-{}", object.name());
        out = fmt::format_to(out, " :parameters () :precondition {} :effect ", value.condition());
        out = format_action_effect(out, value);
    }
    return fmt::format_to(out, ")");
}

template<tyr::TaskKind T, tyr::EnvironmentTag E>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::DurativeAction<T, E>, tf::Repository>>::format(const urd::index_view<tf::DurativeAction<T, E>, tf::Repository>& value,
                                                                               fmt::format_context& context) const
{
    auto out = context.out();
    const auto start = value.start();
    if constexpr (std::same_as<T, LiftedTag>)
        out = fmt::format_to(out, "(:durative-action {}", start.name());
    else
    {
        const auto row = start.row();
        out = fmt::format_to(out, "(:durative-action {}", row.relation().name());
        for (auto object : row.template resolve<tf::Object>())
            out = fmt::format_to(out, "-{}", object.name());
    }
    out = fmt::format_to(out, " :duration (and");
    for (const auto bound : value.min_durations())
        out = fmt::format_to(out, " (>= ?duration {})", bound);
    for (const auto bound : value.strict_min_durations())
        out = fmt::format_to(out, " (> ?duration {})", bound);
    for (const auto bound : value.max_durations())
        out = fmt::format_to(out, " (<= ?duration {})", bound);
    for (const auto bound : value.strict_max_durations())
        out = fmt::format_to(out, " (< ?duration {})", bound);
    for (const auto bound : value.end_min_durations())
        out = fmt::format_to(out, " (at end (>= ?duration {}))", bound);
    for (const auto bound : value.end_strict_min_durations())
        out = fmt::format_to(out, " (at end (> ?duration {}))", bound);
    for (const auto bound : value.end_max_durations())
        out = fmt::format_to(out, " (at end (<= ?duration {}))", bound);
    for (const auto bound : value.end_strict_max_durations())
        out = fmt::format_to(out, " (at end (< ?duration {}))", bound);
    out = fmt::format_to(out, ") :over-all {} :end-condition {} :end-effect (and", value.over_all(), value.end_condition());
    for (const auto effect : value.end_effects())
        out = fmt::format_to(out, " {}", effect);
    if constexpr (tyr::NatureEnvironment<E>)
        out = format_choices(out, value.end_choices());
    out = fmt::format_to(out, ")");
    const auto timed_effects = value.timed_effects();
    if (!timed_effects.empty())
    {
        out = fmt::format_to(out, " :timed-effect (and");
        for (std::size_t i = 0; i < timed_effects.size(); ++i)
            out = fmt::format_to(out,
                                 " (:at-start {} :over-all {} :at-end {})",
                                 value.timed_effect_start_conditions()[i],
                                 value.timed_effect_over_all_conditions()[i],
                                 timed_effects[i]);
        out = fmt::format_to(out, ")");
    }
    return fmt::format_to(out, ")");
}

template<tyr::TaskKind T>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::ActionVariant<T>, tf::Repository>>::format(const urd::index_view<tf::ActionVariant<T>, tf::Repository>& value,
                                                                              fmt::format_context& context) const
{ return std::visit([&](auto action) { return fmt::format_to(context.out(), "{}", action); }, value.variant()); }

template<tyr::TaskKind T>
fmt::format_context::iterator fmt::formatter<urd::index_view<tf::Axiom<T>, tf::Repository>>::format(const urd::index_view<tf::Axiom<T>, tf::Repository>& value,
                                                                                                    fmt::format_context& context) const
{
    if constexpr (std::same_as<T, LiftedTag>)
    {
        // The head binds the variables it names; the others are bound by an exists around the body.
        auto in_head = std::vector<bool>(value.variables().size(), false);
        for (auto term : value.head().terms())
        {
            if (const auto* parameter = std::get_if<tf::ParameterPosition>(&term))
                in_head[parameter->value] = true;
        }
        auto out = fmt::format_to(context.out(), "(:derived {} ", value.head());
        auto existential = false;
        for (std::size_t position = 0; position < in_head.size(); ++position)
        {
            if (in_head[position])
                continue;
            out = fmt::format_to(out, "{}{}", existential ? " " : "(exists (", value.variables()[position]);
            existential = true;
        }
        if (existential)
            return fmt::format_to(out, ") {}))", value.body());
        return fmt::format_to(out, "{})", value.body());
    }
    else
        return fmt::format_to(context.out(), "(:derived {} {})", value.head(), value.body());
}

fmt::format_context::iterator fmt::formatter<urd::index_view<tf::Metric, tf::Repository>>::format(const urd::index_view<tf::Metric, tf::Repository>& value,
                                                                                                  fmt::format_context& context) const
{ return fmt::format_to(context.out(), "(:metric {} {})", value.optimization_direction(), value.fexpr()); }

fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::MetricUnaryOperator, tf::Repository>>::format(const urd::index_view<tf::MetricUnaryOperator, tf::Repository>& value,
                                                                                 fmt::format_context& context) const
{ return fmt::format_to(context.out(), "({} {})", value.operation(), value.operand()); }

fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::MetricBinaryOperator, tf::Repository>>::format(const urd::index_view<tf::MetricBinaryOperator, tf::Repository>& value,
                                                                                  fmt::format_context& context) const
{ return fmt::format_to(context.out(), "({} {} {})", value.operation(), value.left_operand(), value.right_operand()); }

fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::MetricMultiOperator, tf::Repository>>::format(const urd::index_view<tf::MetricMultiOperator, tf::Repository>& value,
                                                                                 fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "({}", value.operation());
    for (auto argument : value.operands())
        out = fmt::format_to(out, " {}", argument);
    return fmt::format_to(out, ")");
}

// Formulas over the state trajectory as PDDL writes them: a state formula as its derived atom, a time-bounded operator
// with its bound before its operands, an interval operator with (interval lower upper) where it is timed.
namespace
{
/// Whether an interval is the whole time line: an untimed operator.
bool untimed(ygg::float_t lower, ygg::float_t upper) { return lower == 0 && upper == std::numeric_limits<ygg::float_t>::infinity(); }
}  // namespace

template<tyr::TaskKind T>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::StateConstraint<T>, tf::Repository>>::format(const urd::index_view<tf::StateConstraint<T>, tf::Repository>& value,
                                                                             fmt::format_context& context) const
{ return fmt::format_to(context.out(), "{}", value.condition()); }

template<tyr::TaskKind T, tf::MultiConstraintOperator O>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::MultiConstraint<T, O>, tf::Repository>>::format(const urd::index_view<tf::MultiConstraint<T, O>, tf::Repository>& value,
                                                                                fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "({}", O::keyword);
    for (const auto operand : value.operands())
        out = fmt::format_to(out, " {}", operand);
    return fmt::format_to(out, ")");
}

template<tyr::TaskKind T, tf::QuantifiedConstraintOperator O>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::QuantifiedConstraint<T, O>, tf::Repository>>::format(const urd::index_view<tf::QuantifiedConstraint<T, O>, tf::Repository>& value,
                                                                                     fmt::format_context& context) const
{ return fmt::format_to(context.out(), "({} ({}) {})", O::keyword, fmt::join(value.variables(), " "), value.operand()); }

template<tyr::TaskKind T, tf::UnaryConstraintOperator O>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::UnaryConstraint<T, O>, tf::Repository>>::format(const urd::index_view<tf::UnaryConstraint<T, O>, tf::Repository>& value,
                                                                                fmt::format_context& context) const
{ return fmt::format_to(context.out(), "({} {})", O::keyword, value.operand()); }

template<tyr::TaskKind T, tf::BinaryConstraintOperator O>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::BinaryConstraint<T, O>, tf::Repository>>::format(const urd::index_view<tf::BinaryConstraint<T, O>, tf::Repository>& value,
                                                                                 fmt::format_context& context) const
{ return fmt::format_to(context.out(), "({} {} {})", O::keyword, value.left_operand(), value.right_operand()); }

template<tyr::TaskKind T, tf::BoundedConstraintOperator O>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::BoundedConstraint<T, O>, tf::Repository>>::format(const urd::index_view<tf::BoundedConstraint<T, O>, tf::Repository>& value,
                                                                                  fmt::format_context& context) const
{ return fmt::format_to(context.out(), "({} {} {})", O::keyword, value.bound(), value.operand()); }

template<tyr::TaskKind T, tf::BoundedBinaryConstraintOperator O>
fmt::format_context::iterator fmt::formatter<urd::index_view<tf::BoundedBinaryConstraint<T, O>, tf::Repository>>::format(
    const urd::index_view<tf::BoundedBinaryConstraint<T, O>, tf::Repository>& value,
    fmt::format_context& context) const
{ return fmt::format_to(context.out(), "({} {} {} {})", O::keyword, value.bound(), value.left_operand(), value.right_operand()); }

template<tyr::TaskKind T, tf::IntervalConstraintOperator O>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::IntervalConstraint<T, O>, tf::Repository>>::format(const urd::index_view<tf::IntervalConstraint<T, O>, tf::Repository>& value,
                                                                                   fmt::format_context& context) const
{
    // hold-during writes its bounds as numbers; once and historically an interval, where they are timed.
    if constexpr (std::same_as<O, tf::HoldDuringTag>)
        return fmt::format_to(context.out(), "({} {} {} {})", O::keyword, value.lower(), value.upper(), value.operand());
    else if (untimed(value.lower(), value.upper()))
        return fmt::format_to(context.out(), "({} {})", O::keyword, value.operand());
    else
        return fmt::format_to(context.out(), "({} (interval {} {}) {})", O::keyword, value.lower(), value.upper(), value.operand());
}

template<tyr::TaskKind T, tf::IntervalBinaryConstraintOperator O>
fmt::format_context::iterator fmt::formatter<urd::index_view<tf::IntervalBinaryConstraint<T, O>, tf::Repository>>::format(
    const urd::index_view<tf::IntervalBinaryConstraint<T, O>, tf::Repository>& value,
    fmt::format_context& context) const
{
    if (untimed(value.lower(), value.upper()))
        return fmt::format_to(context.out(), "({} {} {})", O::keyword, value.left_operand(), value.right_operand());
    return fmt::format_to(context.out(), "({} (interval {} {}) {} {})", O::keyword, value.lower(), value.upper(), value.left_operand(), value.right_operand());
}

template<tyr::TaskKind T>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::PreferenceConstraint<T>, tf::Repository>>::format(const urd::index_view<tf::PreferenceConstraint<T>, tf::Repository>& value,
                                                                                  fmt::format_context& context) const
{ return fmt::format_to(context.out(), "(preference {} {})", value.preference().name(), value.operand()); }

// A domain: its sections each on a line of their own, one level deeper, its predicates and functions one per line
// another level deeper (as loki writes a domain). Its requirements are those a normalized domain may use, and those of
// the predicates and functions it has. Equality, which tyr keeps as the static predicate =, is PDDL's own: required
// (:equality), not declared.
fmt::format_context::iterator fmt::formatter<urd::index_view<tf::Domain, tf::Repository>>::format(const urd::index_view<tf::Domain, tf::Repository>& value,
                                                                                                  fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "(define (domain {})", value.name());
    {
        const auto section = urd::scoped_indent();
        out = fmt::format_to(out, "{}(:requirements :strips :negative-preconditions :conditional-effects :universal-preconditions", urd::new_line());
        for (auto predicate : value.static_predicates())
        {
            if (std::string_view(predicate.name()) == "=")
                out = fmt::format_to(out, " :equality");
        }
        if (!value.derived_predicates().empty())
            out = fmt::format_to(out, " :derived-predicates");
        if (!value.static_functions().empty() || !value.fluent_functions().empty())
            out = fmt::format_to(out, " :numeric-fluents");
        if (value.total_cost_function().has_value())
            out = fmt::format_to(out, " :action-costs");
        out = fmt::format_to(out, ")");
        if (!value.constants().empty())
            out = fmt::format_to(out, "{}(:constants {})", urd::new_line(), fmt::join(value.constants(), " "));
        out = fmt::format_to(out, "{}(:predicates", urd::new_line());
        {
            const auto predicates = urd::scoped_indent();
            for (auto predicate : value.static_predicates())
            {
                if (std::string_view(predicate.name()) != "=")
                    out = fmt::format_to(out, "{}{}", urd::new_line(), predicate);
            }
            for (auto predicate : value.fluent_predicates())
                out = fmt::format_to(out, "{}{}", urd::new_line(), predicate);
            for (auto predicate : value.derived_predicates())
                out = fmt::format_to(out, "{}{}", urd::new_line(), predicate);
        }
        out = fmt::format_to(out, ")");
        // total-time is PDDL's own: no domain declares it.
        if (!value.static_functions().empty() || !value.fluent_functions().empty() || value.total_cost_function().has_value())
        {
            out = fmt::format_to(out, "{}(:functions", urd::new_line());
            {
                const auto functions = urd::scoped_indent();
                for (auto function : value.static_functions())
                    out = fmt::format_to(out, "{}{}", urd::new_line(), function);
                for (auto function : value.fluent_functions())
                    out = fmt::format_to(out, "{}{}", urd::new_line(), function);
                if (const auto function = value.total_cost_function(); function.has_value())
                    out = fmt::format_to(out, "{}{}", urd::new_line(), *function);
            }
            out = fmt::format_to(out, ")");
        }
        for (auto axiom : value.axioms())
            out = fmt::format_to(out, "{}{}", urd::new_line(), axiom);
        tf::for_each_action(value, [&](auto action) { out = fmt::format_to(out, "{}{}", urd::new_line(), action); });
        tf::for_each_durative_action(value, [&](auto durative_action) { out = fmt::format_to(out, "{}{}", urd::new_line(), durative_action); });
    }
    return fmt::format_to(out, "{})", urd::new_line());
}

// A task as the PDDL problem it is: its sections each on a line of their own, one level deeper (as loki writes a task).
// The predicates and axioms a task derives itself are written as loki's task-level sections; the atoms of equality, which
// PDDL knows itself, are not written.
template<tyr::TaskKind T>
fmt::format_context::iterator fmt::formatter<urd::index_view<tf::Task<T>, tf::Repository>>::format(const urd::index_view<tf::Task<T>, tf::Repository>& value,
                                                                                                   fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "(define (problem {})", value.name());
    {
        const auto section = urd::scoped_indent();
        out = fmt::format_to(out, "{}(:domain {})", urd::new_line(), value.domain().name());
        if (!value.derived_predicates().empty())
        {
            out = fmt::format_to(out, "{}(:predicates", urd::new_line());
            {
                const auto predicates = urd::scoped_indent();
                for (auto predicate : value.derived_predicates())
                    out = fmt::format_to(out, "{}{}", urd::new_line(), predicate);
            }
            out = fmt::format_to(out, ")");
        }
        if (!value.objects().empty())
            out = fmt::format_to(out, "{}(:objects {})", urd::new_line(), fmt::join(value.objects(), " "));
        out = fmt::format_to(out, "{}(:init", urd::new_line());
        for (auto atom : value.static_atoms())
        {
            if (std::string_view(atom.row().relation().name()) != "=")
                out = fmt::format_to(out, " {}", atom);
        }
        for (auto atom : value.fluent_atoms())
            out = fmt::format_to(out, " {}", atom);
        for (auto fterm_value : value.static_fterm_values())
            out = fmt::format_to(out, " {}", fterm_value);
        for (auto fterm_value : value.fluent_fterm_values())
            out = fmt::format_to(out, " {}", fterm_value);
        if (const auto fterm_value = value.total_cost_fterm_value(); fterm_value.has_value())
            out = fmt::format_to(out, " {}", *fterm_value);
        out = fmt::format_to(out, ")");
        out = fmt::format_to(out, "{}(:goal {})", urd::new_line(), value.goal());
        if (const auto metric = value.metric(); metric.has_value())
            out = fmt::format_to(out, "{}{}", urd::new_line(), metric.value());
        for (auto axiom : value.axioms())
            out = fmt::format_to(out, "{}{}", urd::new_line(), axiom);
    }
    return fmt::format_to(out, "{})", urd::new_line());
}

fmt::format_context::iterator fmt::formatter<tf::FDRFactView<tf::FluentTag>>::format(const tf::FDRFactView<tf::FluentTag>& value,
                                                                                     fmt::format_context& context) const
{
    if (const auto atom = value.atom(); atom.has_value())
        return fmt::format_to(context.out(), "{}", atom.value());
    auto out = fmt::format_to(context.out(), "(and");
    for (auto atom : value.variable().atoms())
        out = fmt::format_to(out, " (not {})", atom);
    return fmt::format_to(out, ")");
}

fmt::format_context::iterator
fmt::formatter<urd::owning_view<tf::FDRFact<tf::FluentTag>, tf::Repository>>::format(const urd::owning_view<tf::FDRFact<tf::FluentTag>, tf::Repository>& value,
                                                                                     fmt::format_context& context) const
{
    if (const auto atom = value.atom(); atom.has_value())
        return fmt::format_to(context.out(), "{}", atom.value());
    auto out = fmt::format_to(context.out(), "(and");
    for (auto atom : value.variable().atoms())
        out = fmt::format_to(out, " (not {})", atom);
    return fmt::format_to(out, ")");
}

fmt::format_context::iterator fmt::formatter<tf::ActionRowBuilderView>::format(const tf::ActionRowBuilderView& value, fmt::format_context& context) const
{
    // The relation in whatever form the binding holds it (interned, as a staged binding's is); its values as a stored
    // binding's are written (ygg::values_text).
    const auto name = urd::visit_view(value.relation(), [](const auto& action) { return std::string(action.name()); });
    if (value.values().empty())
        return fmt::format_to(context.out(), "({})", name);
    return fmt::format_to(context.out(), "({} {})", name, ygg::values_text(value));
}

fmt::format_context::iterator fmt::formatter<tf::PlanningDomain>::format(const tf::PlanningDomain& value, fmt::format_context& context) const
{ return fmt::format_to(context.out(), "{}", value.domain()); }

template<tyr::TaskKind T>
fmt::format_context::iterator fmt::formatter<tf::PlanningTask<T>>::format(const tf::PlanningTask<T>& value, fmt::format_context& context) const
{ return fmt::format_to(context.out(), "{}\n{}", value.task().domain(), value.task()); }

fmt::format_context::iterator
fmt::formatter<std::pair<tf::ActionVariantView<GroundTag>, tf::PlanFormatting>>::format(const std::pair<tf::ActionVariantView<GroundTag>, tf::PlanFormatting>& value,
                                                                                 fmt::format_context& context) const
{ return fmt::format_to(context.out(), "{}", std::make_pair(tf::row_of(value.first), value.second)); }

// Each family's formatter, once for each record of the family the repository stores.
template struct fmt::formatter<urd::index_view<tf::StateConstraint<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::MultiConstraint<LiftedTag, tf::AndTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::MultiConstraint<LiftedTag, tf::OrTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::QuantifiedConstraint<LiftedTag, tf::ForallTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::QuantifiedConstraint<LiftedTag, tf::ExistsTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<LiftedTag, tf::NotTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<LiftedTag, tf::AtEndTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<LiftedTag, tf::AlwaysTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<LiftedTag, tf::SometimeTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<LiftedTag, tf::AtMostOnceTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<LiftedTag, tf::NextTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<LiftedTag, tf::WeakNextTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<LiftedTag, tf::YesterdayTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<LiftedTag, tf::WeakYesterdayTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BinaryConstraint<LiftedTag, tf::SometimeAfterTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BinaryConstraint<LiftedTag, tf::SometimeBeforeTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BoundedConstraint<LiftedTag, tf::WithinTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BoundedConstraint<LiftedTag, tf::HoldAfterTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BoundedBinaryConstraint<LiftedTag, tf::AlwaysWithinTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalConstraint<LiftedTag, tf::HoldDuringTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalConstraint<LiftedTag, tf::OnceTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalConstraint<LiftedTag, tf::HistoricallyTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalBinaryConstraint<LiftedTag, tf::UntilTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalBinaryConstraint<LiftedTag, tf::ReleaseTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalBinaryConstraint<LiftedTag, tf::SinceTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalBinaryConstraint<LiftedTag, tf::TriggersTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::PreferenceConstraint<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::StateConstraint<GroundTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::MultiConstraint<GroundTag, tf::AndTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::MultiConstraint<GroundTag, tf::OrTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<GroundTag, tf::NotTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<GroundTag, tf::AtEndTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<GroundTag, tf::AlwaysTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<GroundTag, tf::SometimeTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<GroundTag, tf::AtMostOnceTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<GroundTag, tf::NextTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<GroundTag, tf::WeakNextTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<GroundTag, tf::YesterdayTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryConstraint<GroundTag, tf::WeakYesterdayTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BinaryConstraint<GroundTag, tf::SometimeAfterTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BinaryConstraint<GroundTag, tf::SometimeBeforeTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BoundedConstraint<GroundTag, tf::WithinTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BoundedConstraint<GroundTag, tf::HoldAfterTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BoundedBinaryConstraint<GroundTag, tf::AlwaysWithinTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalConstraint<GroundTag, tf::HoldDuringTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalConstraint<GroundTag, tf::OnceTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalConstraint<GroundTag, tf::HistoricallyTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalBinaryConstraint<GroundTag, tf::UntilTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalBinaryConstraint<GroundTag, tf::ReleaseTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalBinaryConstraint<GroundTag, tf::SinceTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::IntervalBinaryConstraint<GroundTag, tf::TriggersTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::PreferenceConstraint<GroundTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ConjunctiveEffect<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ConjunctiveEffect<GroundTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ConditionalEffect<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ConditionalEffect<GroundTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ActionVariant<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ActionVariant<GroundTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Axiom<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Axiom<GroundTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Task<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Task<GroundTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Outcome<LiftedTag, tyr::NondeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Outcome<LiftedTag, tyr::ProbabilisticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Outcome<LiftedTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::OneOfEffect<LiftedTag, tyr::NondeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::OneOfEffect<LiftedTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ProbabilisticEffect<LiftedTag, tyr::ProbabilisticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ProbabilisticEffect<LiftedTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Action<LiftedTag, tyr::DeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::DurativeAction<LiftedTag, tyr::DeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Action<LiftedTag, tyr::NondeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::DurativeAction<LiftedTag, tyr::NondeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Action<LiftedTag, tyr::ProbabilisticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::DurativeAction<LiftedTag, tyr::ProbabilisticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Action<LiftedTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::DurativeAction<LiftedTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Outcome<GroundTag, tyr::NondeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Outcome<GroundTag, tyr::ProbabilisticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Outcome<GroundTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::OneOfEffect<GroundTag, tyr::NondeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::OneOfEffect<GroundTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ProbabilisticEffect<GroundTag, tyr::ProbabilisticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ProbabilisticEffect<GroundTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Action<GroundTag, tyr::DeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::DurativeAction<GroundTag, tyr::DeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Action<GroundTag, tyr::NondeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::DurativeAction<GroundTag, tyr::NondeterministicTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Action<GroundTag, tyr::ProbabilisticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::DurativeAction<GroundTag, tyr::ProbabilisticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Action<GroundTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::DurativeAction<GroundTag, tyr::GeneralTag>, tf::Repository>>;
template struct fmt::formatter<tf::PlanningTask<LiftedTag>>;
template struct fmt::formatter<tf::PlanningTask<GroundTag>>;
