// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/formatter.hpp"

#include "tyr/formalism/declarations_instantiations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unification/substitution.hpp"
#include "tyr/formalism/variable_dependency_graph.hpp"

#include <boost/mp11/algorithm.hpp>
#include <concepts>
#include <cstddef>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <string_view>
#include <type_traits>
#include <urd/dot.hpp>
#include <urd/format.hpp>
#include <urd/out_of_line_instantiations.hpp>
#include <variant>
#include <yggdrasil/formalism/formatter.hpp>
#include <yggdrasil/formatting/cista_formatters.hpp>

fmt::format_context::iterator fmt::formatter<tyr::formalism::Repository>::format(const tyr::formalism::Repository& value, fmt::format_context& context) const
{
    using Repository = tyr::formalism::Repository;
    using Types = boost::mp11::mp_append<Repository::SymbolTypes, boost::mp11::mp_transform<ygg::Row, Repository::RelationTypes>>;
    auto out = context.out();
    auto separator = std::string_view {};
    boost::mp11::mp_for_each<boost::mp11::mp_transform<std::type_identity, Types>>(
        [&]<typename T>(std::type_identity<T>)
        {
            auto count = std::size_t { 0 };
            auto memory = std::size_t { 0 };
            for (const auto* layer = &value; layer; layer = layer->parent())
            {
                count += layer->template own_size<T>();
                memory += layer->template memory_usage<T>();
            }
            if (count > 0)
            {
                out = fmt::format_to(out, "{}[Repository] {}: count={}, memory={} bytes", separator, T::name, count, memory);
                separator = "\n";
            }
        });
    return out;
}

fmt::format_context::iterator fmt::formatter<tyr::formalism::ParameterPosition>::format(const tyr::formalism::ParameterPosition& value,
                                                                                        fmt::format_context& context) const
{ return fmt::format_to(context.out(), "?x{}", value.value); }

fmt::format_context::iterator fmt::formatter<tyr::formalism::Duration>::format(const tyr::formalism::Duration& /*value*/, fmt::format_context& context) const
{ return fmt::format_to(context.out(), "?duration"); }

// What each shared record is in PDDL. A list is written as its elements, each after a space, so that an empty one leaves
// its parentheses closed: (and), (p). A lifted atom or function term writes a parameter as the variable its parameters
// name at that index. A ground condition writes its facts as the literals they stand for (fdr_fact_view.hpp).

namespace tf = tyr::formalism;
using tyr::GroundTag;
using tyr::LiftedTag;

fmt::format_context::iterator fmt::formatter<urd::index_view<tf::Object, tf::Repository>>::format(const urd::index_view<tf::Object, tf::Repository>& value,
                                                                                                  fmt::format_context& context) const
{ return fmt::format_to(context.out(), "{}", value.name()); }

fmt::format_context::iterator fmt::formatter<urd::index_view<tf::Variable, tf::Repository>>::format(const urd::index_view<tf::Variable, tf::Repository>& value,
                                                                                                    fmt::format_context& context) const
{ return fmt::format_to(context.out(), "{}", value.name()); }

template<tf::FactKind F>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::Predicate<F>, tf::Repository>>::format(const urd::index_view<tf::Predicate<F>, tf::Repository>& value,
                                                                          fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "({}", value.name());
    for (std::size_t position = 0; position < value.arity(); ++position)
        out = fmt::format_to(out, " ?x{}", position);
    return fmt::format_to(out, ")");
}

template<tf::FactKind F>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::Function<F>, tf::Repository>>::format(const urd::index_view<tf::Function<F>, tf::Repository>& value,
                                                                         fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "({}", value.name());
    for (std::size_t position = 0; position < value.arity(); ++position)
        out = fmt::format_to(out, " ?x{}", position);
    return fmt::format_to(out, ")");
}

template<tyr::TaskKind T, tf::FactKind F>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::Atom<T, F>, tf::Repository>>::format(const urd::index_view<tf::Atom<T, F>, tf::Repository>& value,
                                                                        fmt::format_context& context) const
{
    if constexpr (std::same_as<T, GroundTag>)
        return fmt::format_to(context.out(), "{}", value.row());
    else
    {
        // A parameter is written as the variable its parameters name at its index.
        const auto variables = value.parameters().variables();
        auto out = fmt::format_to(context.out(), "({}", value.predicate().name());
        for (auto term : value.terms())
        {
            if (const auto* parameter = std::get_if<tf::ParameterPosition>(&term))
                out = fmt::format_to(out, " {}", variables[parameter->value]);
            else
                out = fmt::format_to(out, " {}", term);
        }
        return fmt::format_to(out, ")");
    }
}

template<tyr::TaskKind T, tf::FactKind F>
fmt::format_context::iterator fmt::formatter<tf::LiteralView<T, F>>::format(const tf::LiteralView<T, F>& value, fmt::format_context& context) const
{
    if (value.polarity())
        return fmt::format_to(context.out(), "{}", value.atom());
    return fmt::format_to(context.out(), "(not {})", value.atom());
}

template<tyr::TaskKind T, tf::FactKind F>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::FunctionTerm<T, F>, tf::Repository>>::format(const urd::index_view<tf::FunctionTerm<T, F>, tf::Repository>& value,
                                                                                fmt::format_context& context) const
{
    if constexpr (std::same_as<T, GroundTag>)
        return fmt::format_to(context.out(), "{}", value.row());
    else
    {
        // A parameter is written as the variable its parameters name at its index.
        const auto variables = value.parameters().variables();
        auto out = fmt::format_to(context.out(), "({}", value.function().name());
        for (auto term : value.terms())
        {
            if (const auto* parameter = std::get_if<tf::ParameterPosition>(&term))
                out = fmt::format_to(out, " {}", variables[parameter->value]);
            else
                out = fmt::format_to(out, " {}", term);
        }
        return fmt::format_to(out, ")");
    }
}

template<tyr::TaskKind T, tf::FactKind F>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::FunctionTermValue<T, F>, tf::Repository>>::format(const urd::index_view<tf::FunctionTermValue<T, F>, tf::Repository>& value,
                                                                                     fmt::format_context& context) const
{ return fmt::format_to(context.out(), "(= {} {})", value.fterm(), value.value()); }

template<tyr::TaskKind T, tf::OperatorKind O>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::UnaryOperator<T, O>, tf::Repository>>::format(const urd::index_view<tf::UnaryOperator<T, O>, tf::Repository>& value,
                                                                                 fmt::format_context& context) const
{ return fmt::format_to(context.out(), "({} {})", value.operation(), value.operand()); }

template<tyr::TaskKind T, tf::OperatorKind O>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::BinaryOperator<T, O>, tf::Repository>>::format(const urd::index_view<tf::BinaryOperator<T, O>, tf::Repository>& value,
                                                                                  fmt::format_context& context) const
{
    // PDDL compares with =, <, <=, > and >=: a != b is (not (= a b)).
    if constexpr (std::same_as<O, tf::BooleanOperatorKind>)
    {
        if (value.operation() == tf::BooleanOperatorKind::Ne)
            return fmt::format_to(context.out(), "(not (= {} {}))", value.left_operand(), value.right_operand());
    }
    return fmt::format_to(context.out(), "({} {} {})", value.operation(), value.left_operand(), value.right_operand());
}

template<tyr::TaskKind T, tf::OperatorKind O>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::MultiOperator<T, O>, tf::Repository>>::format(const urd::index_view<tf::MultiOperator<T, O>, tf::Repository>& value,
                                                                                 fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "({}", value.operation());
    for (auto argument : value.operands())
        out = fmt::format_to(out, " {}", argument);
    return fmt::format_to(out, ")");
}

template<tyr::TaskKind T, tf::FactKind F>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::NumericEffect<T, F>, tf::Repository>>::format(const urd::index_view<tf::NumericEffect<T, F>, tf::Repository>& value,
                                                                                 fmt::format_context& context) const
{ return fmt::format_to(context.out(), "({} {} {})", value.operation(), value.fterm(), value.fexpr()); }

template<tyr::TaskKind T>
fmt::format_context::iterator
fmt::formatter<urd::index_view<tf::ConjunctiveCondition<T>, tf::Repository>>::format(const urd::index_view<tf::ConjunctiveCondition<T>, tf::Repository>& value,
                                                                                     fmt::format_context& context) const
{
    auto out = fmt::format_to(context.out(), "(and");
    if constexpr (std::same_as<T, LiftedTag>)
    {
        for (auto literal : value.static_literals())
            out = fmt::format_to(out, " {}", literal);
        for (auto literal : value.fluent_literals())
            out = fmt::format_to(out, " {}", literal);
        for (auto literal : value.derived_literals())
            out = fmt::format_to(out, " {}", literal);
        for (auto constraint : value.numeric_constraints())
            out = fmt::format_to(out, " {}", constraint);
    }
    else
    {
        for (auto literal : value.static_literals())
            out = fmt::format_to(out, " {}", literal);
        for (auto literal : value.derived_literals())
            out = fmt::format_to(out, " {}", literal);
        for (auto fact : value.positive_facts())
            out = fmt::format_to(out, " {}", fact);
        // A fact that must not hold: its atom false, or, where its variable holds none of its atoms, one of them true.
        for (const auto& fact : value.negative_facts())
        {
            if (const auto atom = fact.atom(); atom.has_value())
                out = fmt::format_to(out, " (not {})", atom.value());
            else
                out = fmt::format_to(out, " (or {})", fmt::join(fact.variable().atoms(), " "));
        }
        for (auto constraint : value.numeric_constraints())
            out = fmt::format_to(out, " {}", constraint);
    }
    return fmt::format_to(out, ")");
}

template<typename R>
fmt::format_context::iterator fmt::formatter<ygg::RowView<R, tf::Repository>>::format(const ygg::RowView<R, tf::Repository>& value,
                                                                                      fmt::format_context& context) const
{
    // An axiom or a rule has no name: its binding is its values.
    if constexpr (std::same_as<R, tf::Axiom<LiftedTag>> || std::same_as<R, tyr::formalism::Rule<LiftedTag>>)
        return fmt::format_to(context.out(), "{}", ygg::values_text(value));
    else
    {
        if (value.values().empty())
            return fmt::format_to(context.out(), "({})", value.relation().name());
        return fmt::format_to(context.out(), "({} {})", value.relation().name(), ygg::values_text(value));
    }
}

/// One DOT graph per kind of binary dependency, named after it: the condition's parameters, adjacent where they occur
/// together in a literal (or constraint) of that kind.
fmt::format_context::iterator fmt::formatter<tf::VariableDependencyGraph>::format(const tf::VariableDependencyGraph& value, fmt::format_context& context) const
{
    const auto& binary = value.binary();
    const auto parameter = [](const auto& /*graph*/, tf::ParameterPosition v) { return v; };
    return fmt::format_to(context.out(),
                          "{}{}{}{}{}{}{}",
                          urd::to_dot(binary.static_positive_literal, parameter, urd::unlabeled, "static_positive_literal"),
                          urd::to_dot(binary.static_negative_literal, parameter, urd::unlabeled, "static_negative_literal"),
                          urd::to_dot(binary.fluent_positive_literal, parameter, urd::unlabeled, "fluent_positive_literal"),
                          urd::to_dot(binary.fluent_negative_literal, parameter, urd::unlabeled, "fluent_negative_literal"),
                          urd::to_dot(binary.derived_positive_literal, parameter, urd::unlabeled, "derived_positive_literal"),
                          urd::to_dot(binary.derived_negative_literal, parameter, urd::unlabeled, "derived_negative_literal"),
                          urd::to_dot(binary.numeric_constraint, parameter, urd::unlabeled, "numeric_constraint"));
}

// Each family's formatter, once for each record of the family the repository stores.
template struct fmt::formatter<urd::index_view<tf::Predicate<tf::StaticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Predicate<tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Predicate<tf::DerivedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Function<tf::StaticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Function<tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Function<tf::TotalCostTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Function<tf::TotalTimeTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Atom<LiftedTag, tf::StaticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Atom<LiftedTag, tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Atom<LiftedTag, tf::DerivedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Atom<GroundTag, tf::StaticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Atom<GroundTag, tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::Atom<GroundTag, tf::DerivedTag>, tf::Repository>>;
template struct fmt::formatter<tf::LiteralView<LiftedTag, tf::StaticTag>>;
template struct fmt::formatter<tf::LiteralView<LiftedTag, tf::FluentTag>>;
template struct fmt::formatter<tf::LiteralView<LiftedTag, tf::DerivedTag>>;
template struct fmt::formatter<tf::LiteralView<GroundTag, tf::StaticTag>>;
template struct fmt::formatter<tf::LiteralView<GroundTag, tf::FluentTag>>;
template struct fmt::formatter<tf::LiteralView<GroundTag, tf::DerivedTag>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTerm<LiftedTag, tf::StaticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTerm<LiftedTag, tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTerm<LiftedTag, tf::TotalCostTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTerm<LiftedTag, tf::TotalTimeTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTerm<GroundTag, tf::StaticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTerm<GroundTag, tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTerm<GroundTag, tf::TotalCostTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTerm<GroundTag, tf::TotalTimeTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTermValue<GroundTag, tf::StaticTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTermValue<GroundTag, tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::FunctionTermValue<GroundTag, tf::TotalCostTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryOperator<LiftedTag, tf::ArithmeticOperatorKind>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::UnaryOperator<GroundTag, tf::ArithmeticOperatorKind>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BinaryOperator<LiftedTag, tf::ArithmeticOperatorKind>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BinaryOperator<LiftedTag, tf::BooleanOperatorKind>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BinaryOperator<GroundTag, tf::ArithmeticOperatorKind>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::BinaryOperator<GroundTag, tf::BooleanOperatorKind>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::MultiOperator<LiftedTag, tf::ArithmeticOperatorKind>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::MultiOperator<GroundTag, tf::ArithmeticOperatorKind>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::NumericEffect<LiftedTag, tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::NumericEffect<LiftedTag, tf::TotalCostTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::NumericEffect<GroundTag, tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::NumericEffect<GroundTag, tf::TotalCostTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ConjunctiveCondition<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<urd::index_view<tf::ConjunctiveCondition<GroundTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tf::Predicate<tf::StaticTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tf::Predicate<tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tf::Predicate<tf::DerivedTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tf::Function<tf::StaticTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tf::Function<tf::FluentTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tf::Function<tf::TotalCostTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tf::Function<tf::TotalTimeTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tf::ActionVariant<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tf::Axiom<LiftedTag>, tf::Repository>>;
template struct fmt::formatter<ygg::RowView<tyr::formalism::Rule<LiftedTag>, tf::Repository>>;

template<typename T>
fmt::format_context::iterator
fmt::formatter<tyr::formalism::unification::SubstitutionFunction<T>>::format(const tyr::formalism::unification::SubstitutionFunction<T>& value,
                                                                             fmt::format_context& ctx) const
{
    auto out = fmt::format_to(ctx.out(), "SubstitutionFunction(");
    auto separator = "";
    for (const auto parameter : value.parameters())
    {
        if (const auto& bound = *value.try_get(parameter); bound.has_value())
            out = fmt::format_to(out, "{}{}={}", separator, parameter, *bound);
        else
            out = fmt::format_to(out, "{}{}=_", separator, parameter);
        separator = ", ";
    }
    return fmt::format_to(out, ")");
}

template struct fmt::formatter<tyr::formalism::unification::SubstitutionFunction<tyr::formalism::Term>>;
template struct fmt::formatter<tyr::formalism::unification::SubstitutionFunction<urd::index<tyr::formalism::Object>>>;

// The writers of the repository's builders and their views, and the comparisons and hashes of the builders
// (urd::out_of_line: tyr/formalism/declarations.hpp).
URD_OUT_OF_LINE(tf::Repository, 117)
