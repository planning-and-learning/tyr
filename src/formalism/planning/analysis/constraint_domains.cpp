// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "constraint_domains.hpp"

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/binary_constraint_view.hpp"
#include "tyr/formalism/planning/bounded_binary_constraint_view.hpp"
#include "tyr/formalism/planning/bounded_constraint_view.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_view.hpp"
#include "tyr/formalism/planning/interval_constraint_view.hpp"
#include "tyr/formalism/planning/multi_constraint_view.hpp"
#include "tyr/formalism/planning/preference_constraint_view.hpp"
#include "tyr/formalism/planning/quantified_constraint_view.hpp"
#include "tyr/formalism/planning/state_constraint_view.hpp"
#include "tyr/formalism/planning/unary_constraint_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <optional>
#include <urd/elements/children.hpp>
#include <utility>
#include <variant>
#include <vector>

namespace tyr::formalism::analysis
{
namespace
{
/// A guard of a formula: a literal of a state formula's condition that, never holding, makes it false; or a condition of
/// static literals only that, always holding, makes it true.
using Guard = std::variant<urd::index<formalism::Literal<LiftedTag, formalism::StaticTag>>,
                           urd::index<formalism::Literal<LiftedTag, formalism::FluentTag>>,
                           urd::index<formalism::Literal<LiftedTag, formalism::DerivedTag>>,
                           urd::index<formalism::ConjunctiveCondition<LiftedTag>>>;
using GuardSet = urd::Store<urd::set<Guard>>;

/// The guards of a formula: those each of which alone makes it false (`falsify`: a literal that never holds) or true
/// (`verify`: a static condition that holds) in every trajectory.
struct Guards
{
    GuardSet falsify;
    GuardSet verify;
};

GuardSet united(const GuardSet& left, const GuardSet& right)
{
    auto result = left;
    result.insert(right.begin(), right.end());
    return result;
}

GuardSet intersected(const GuardSet& left, const GuardSet& right)
{
    auto result = GuardSet {};
    for (const auto guard : left)
        if (right.contains(guard))
            result.insert(guard);
    return result;
}

/// Whether an atom reads a position from `first` on (a variable of a quantifier there or deeper).
template<formalism::FactKind F>
bool reads_from(formalism::AtomView<LiftedTag, F> atom, std::uint32_t first)
{
    for (const auto term : atom.terms())
        if (const auto* parameter = std::get_if<formalism::ParameterPosition>(&term); parameter != nullptr && parameter->value >= first)
            return true;
    return false;
}

/// Whether a guard reads a position from `first` on: its literal's atom, or one of its condition's.
bool reads_from(const Guard& guard, std::uint32_t first, const formalism::Repository& repository)
{
    return std::visit(
        [&]<typename R>(urd::index<R> index)
        {
            const auto record = repository.view(index);
            if constexpr (std::same_as<R, formalism::ConjunctiveCondition<LiftedTag>>)
                return std::ranges::any_of(record.template literals<formalism::StaticTag>(), [&](auto literal) { return reads_from(literal.atom(), first); });
            else
                return reads_from(record.atom(), first);
        },
        guard);
}

/// A state formula's guards: its positive literals and its negated static ones (each, never holding, makes it false), and
/// the condition itself where it is static literals only (holding, it makes it true).
Guards state_guards(formalism::ConjunctiveConditionView<LiftedTag> condition)
{
    auto result = Guards {};
    for (const auto literal : condition.template literals<formalism::StaticTag>())
        result.falsify.insert(Guard(literal.index()));
    for (const auto literal : condition.template literals<formalism::FluentTag>())
        if (literal.polarity())
            result.falsify.insert(Guard(literal.index()));
    for (const auto literal : condition.template literals<formalism::DerivedTag>())
        if (literal.polarity())
            result.falsify.insert(Guard(literal.index()));
    if (condition.template literals<formalism::FluentTag>().empty() && condition.template literals<formalism::DerivedTag>().empty()
        && condition.numeric_constraints().empty() && !condition.template literals<formalism::StaticTag>().empty())
        result.verify.insert(Guard(condition.index()));
    return result;
}

/// A formula's guards (its record's, visited).
Guards guards_of(formalism::ConstraintView<LiftedTag> constraint, std::uint32_t depth, const formalism::Repository& repository);

/// An operator that only its operand never holding decides: false then (its operand's falsifying guards).
Guards falsifying(formalism::ConstraintView<LiftedTag> operand, std::uint32_t depth, const formalism::Repository& repository)
{ return Guards { guards_of(operand, depth, repository).falsify, {} }; }

/// An operator that only its operand always holding decides: true then (its operand's verifying guards).
Guards verifying(formalism::ConstraintView<LiftedTag> operand, std::uint32_t depth, const formalism::Repository& repository)
{ return Guards { {}, guards_of(operand, depth, repository).verify }; }

/// A state formula: its condition's guards.
Guards guards_of(formalism::StateConstraintView<LiftedTag> record, std::uint32_t /*depth*/, const formalism::Repository& /*repository*/)
{ return state_guards(record.condition()); }

/// A conjunction is false where any operand is, true where all are (no operand: neither).
Guards guards_of(formalism::MultiConstraintView<LiftedTag, formalism::AndTag> record, std::uint32_t depth, const formalism::Repository& repository)
{
    auto result = std::optional<Guards>();
    for (const auto operand : record.operands())
    {
        const auto guards = guards_of(operand, depth, repository);
        result = result.has_value() ? Guards { united(result->falsify, guards.falsify), intersected(result->verify, guards.verify) } : guards;
    }
    return result.value_or(Guards {});
}

/// A disjunction is false where all operands are, true where any is (no operand: neither).
Guards guards_of(formalism::MultiConstraintView<LiftedTag, formalism::OrTag> record, std::uint32_t depth, const formalism::Repository& repository)
{
    auto result = std::optional<Guards>();
    for (const auto operand : record.operands())
    {
        const auto guards = guards_of(operand, depth, repository);
        result = result.has_value() ? Guards { intersected(result->falsify, guards.falsify), united(result->verify, guards.verify) } : guards;
    }
    return result.value_or(Guards {});
}

/// A nested quantifier: its operand's guards that read none of its variables decide each instance alike, so it too (over
/// the objects, which are never none).
template<formalism::QuantifiedConstraintOperator O>
Guards guards_of(formalism::QuantifiedConstraintView<LiftedTag, O> record, std::uint32_t depth, const formalism::Repository& repository)
{
    const auto inner = guards_of(record.operand(), depth + static_cast<std::uint32_t>(record.variables().size()), repository);
    auto result = Guards {};
    for (const auto guard : inner.falsify)
        if (!reads_from(guard, depth, repository))
            result.falsify.insert(guard);
    for (const auto guard : inner.verify)
        if (!reads_from(guard, depth, repository))
            result.verify.insert(guard);
    return result;
}

/// A preference inside a formula: its formula's.
Guards guards_of(formalism::PreferenceConstraintView<LiftedTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return guards_of(record.operand(), depth, repository); }

Guards guards_of(formalism::UnaryConstraintView<LiftedTag, formalism::NotTag> record, std::uint32_t depth, const formalism::Repository& repository)
{
    const auto operand = guards_of(record.operand(), depth, repository);
    return Guards { operand.verify, operand.falsify };
}

/// Over the whole trajectory (never empty): false or true where its operand is in every state.
Guards guards_of(formalism::UnaryConstraintView<LiftedTag, formalism::AtEndTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return guards_of(record.operand(), depth, repository); }

Guards guards_of(formalism::UnaryConstraintView<LiftedTag, formalism::AlwaysTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return guards_of(record.operand(), depth, repository); }

Guards guards_of(formalism::UnaryConstraintView<LiftedTag, formalism::SometimeTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return guards_of(record.operand(), depth, repository); }

/// True where its operand never holds.
Guards guards_of(formalism::UnaryConstraintView<LiftedTag, formalism::AtMostOnceTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return Guards { {}, guards_of(record.operand(), depth, repository).falsify }; }

/// A strong step: false where its operand never holds (and at the trajectory's end or start).
Guards guards_of(formalism::UnaryConstraintView<LiftedTag, formalism::NextTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return falsifying(record.operand(), depth, repository); }

Guards guards_of(formalism::UnaryConstraintView<LiftedTag, formalism::YesterdayTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return falsifying(record.operand(), depth, repository); }

/// A weak step: true where its operand always holds (and at the trajectory's end or start).
Guards guards_of(formalism::UnaryConstraintView<LiftedTag, formalism::WeakNextTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return verifying(record.operand(), depth, repository); }

Guards guards_of(formalism::UnaryConstraintView<LiftedTag, formalism::WeakYesterdayTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return verifying(record.operand(), depth, repository); }

/// Wherever the left side holds, the right then or later: true where the left never holds or the right always does.
Guards guards_of(formalism::BinaryConstraintView<LiftedTag, formalism::SometimeAfterTag> record, std::uint32_t depth, const formalism::Repository& repository)
{
    return Guards { {},
                    united(guards_of(record.left_operand(), depth, repository).falsify, guards_of(record.right_operand(), depth, repository).verify) };
}

/// The left side not before the right held: true where the left never holds.
Guards guards_of(formalism::BinaryConstraintView<LiftedTag, formalism::SometimeBeforeTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return Guards { {}, guards_of(record.left_operand(), depth, repository).falsify }; }

/// An eventually over a window: false where its operand never holds (the window may be missed: never true for good).
Guards guards_of(formalism::BoundedConstraintView<LiftedTag, formalism::WithinTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return falsifying(record.operand(), depth, repository); }

Guards guards_of(formalism::IntervalConstraintView<LiftedTag, formalism::OnceTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return falsifying(record.operand(), depth, repository); }

/// An always over a window: true where its operand always holds (the window may be empty: never false for good).
Guards guards_of(formalism::BoundedConstraintView<LiftedTag, formalism::HoldAfterTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return verifying(record.operand(), depth, repository); }

Guards guards_of(formalism::IntervalConstraintView<LiftedTag, formalism::HoldDuringTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return verifying(record.operand(), depth, repository); }

Guards guards_of(formalism::IntervalConstraintView<LiftedTag, formalism::HistoricallyTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return verifying(record.operand(), depth, repository); }

/// Wherever the left side holds, the right within the bound: true where the left never holds or the right always does.
Guards
guards_of(formalism::BoundedBinaryConstraintView<LiftedTag, formalism::AlwaysWithinTag> record, std::uint32_t depth, const formalism::Repository& repository)
{
    return Guards { {},
                    united(guards_of(record.left_operand(), depth, repository).falsify, guards_of(record.right_operand(), depth, repository).verify) };
}

/// An occurrence of the right side required: false where it never holds.
Guards guards_of(formalism::IntervalBinaryConstraintView<LiftedTag, formalism::UntilTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return falsifying(record.right_operand(), depth, repository); }

Guards guards_of(formalism::IntervalBinaryConstraintView<LiftedTag, formalism::SinceTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return falsifying(record.right_operand(), depth, repository); }

/// The right side held throughout unless released: true where it always holds.
Guards guards_of(formalism::IntervalBinaryConstraintView<LiftedTag, formalism::ReleaseTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return verifying(record.right_operand(), depth, repository); }

Guards guards_of(formalism::IntervalBinaryConstraintView<LiftedTag, formalism::TriggersTag> record, std::uint32_t depth, const formalism::Repository& repository)
{ return verifying(record.right_operand(), depth, repository); }

Guards guards_of(formalism::ConstraintView<LiftedTag> constraint, std::uint32_t depth, const formalism::Repository& repository)
{ return std::visit([&](const auto& record) { return guards_of(record, depth, repository); }, constraint); }

/**
 * The domains of the variables of each quantifier of a formula: a quantifier's restricted by its operand's guards, every
 * other record passing its operands on.
 */

template<formalism::FactKind F>
const TmpPredicateDomainMap<F>& predicate_domains(const ConstraintFacts& facts)
{
    if constexpr (std::same_as<F, formalism::StaticTag>)
        return facts.static_predicate_domains;
    else if constexpr (std::same_as<F, formalism::FluentTag>)
        return facts.fluent_predicate_domains;
    else
        return facts.derived_predicate_domains;
}

/// The objects of an atom with the variable at `position` bound to `object`: none where it reads another variable.
template<formalism::FactKind F>
std::optional<std::vector<urd::index<formalism::Object>>> objects_with(formalism::AtomView<LiftedTag, F> atom, std::uint32_t position, urd::index<formalism::Object> object)
{
    auto objects = std::vector<urd::index<formalism::Object>>();
    auto bound = true;
    for (const auto term : atom.terms())
        std::visit(
            [&]<typename T>(const T& value)
            {
                if constexpr (!std::same_as<T, formalism::ParameterPosition>)
                    objects.push_back(value.index());
                else if (value.value == position)
                    objects.push_back(object);
                else
                    bound = false;
            },
            term);
    if (!bound)
        return std::nullopt;
    return objects;
}

/// Whether a static literal holds with the variable at `position` bound to `object`: none where it reads another variable.
std::optional<bool> holds_with(formalism::LiteralView<LiftedTag, formalism::StaticTag> literal,
                               std::uint32_t position,
                               urd::index<formalism::Object> object,
                               const ConstraintFacts& facts)
{
    const auto objects = objects_with(literal.atom(), position, object);
    if (!objects.has_value())
        return std::nullopt;
    return facts.static_atoms.contains(std::pair(literal.atom().predicate().index(), *objects)) == literal.polarity();
}

/// Keeps in `domain` the objects `keep` accepts.
template<typename Keep>
void restrict_domain(urd::Store<urd::set<urd::index<formalism::Object>>>& domain, Keep keep)
{
    auto kept = urd::Store<urd::set<urd::index<formalism::Object>>> {};
    for (const auto object : domain)
        if (keep(object))
            kept.insert(object);
    domain = std::move(kept);
}

/// The variables of the quantifier at [depth, depth + count) a guard reads, by position; empty where it also reads one
/// outside them.
template<formalism::FactKind F>
void read_positions(formalism::AtomView<LiftedTag, F> atom, std::uint32_t depth, std::uint32_t count, std::vector<std::uint32_t>& out, bool& outside)
{
    for (const auto term : atom.terms())
        if (const auto* parameter = std::get_if<formalism::ParameterPosition>(&term))
        {
            if (parameter->value >= depth && parameter->value < depth + count)
                out.push_back(parameter->value);
            else
                outside = true;
        }
}

/// Restricts the domains of the quantifier's variables at [depth, depth + count) by a literal that, never holding, makes
/// the quantifier's operand its identity: a positive literal to its predicate's domain at each position a variable is
/// read; a negated static one over a single variable to the objects for which its atom is not statically true.
template<formalism::FactKind F>
void restrict_by_literal(formalism::LiteralView<LiftedTag, F> literal,
                         std::uint32_t depth,
                         std::uint32_t count,
                         const ConstraintFacts& facts,
                         std::vector<urd::Store<urd::set<urd::index<formalism::Object>>>>& domains)
{
    const auto atom = literal.atom();
    if (literal.polarity())
    {
        const auto& domains_of_predicate = predicate_domains<F>(facts).at(atom.predicate().index());
        auto position = std::size_t { 0 };
        for (const auto term : atom.terms())
        {
            if (const auto* parameter = std::get_if<formalism::ParameterPosition>(&term);
                parameter != nullptr && parameter->value >= depth && parameter->value < depth + count)
                restrict_domain(domains[parameter->value - depth], [&](urd::index<formalism::Object> object) { return domains_of_predicate[position].objects.contains(object); });
            ++position;
        }
    }
    else if constexpr (std::same_as<F, formalism::StaticTag>)
    {
        auto read = std::vector<std::uint32_t>();
        auto outside = false;
        read_positions(atom, depth, count, read, outside);
        if (outside || read.empty() || std::ranges::any_of(read, [&](std::uint32_t position) { return position != read.front(); }))
            return;
        restrict_domain(domains[read.front() - depth],
                        [&](urd::index<formalism::Object> object) { return holds_with(literal, read.front(), object, facts).value_or(true); });
    }
}

/// Restricts the domain of the single variable of the quantifier at [depth, depth + count) a static condition reads (and
/// nothing else) to the objects for which it does not hold: where it holds, the quantifier's operand is its identity.
void restrict_by_condition(formalism::ConjunctiveConditionView<LiftedTag> condition,
                           std::uint32_t depth,
                           std::uint32_t count,
                           const ConstraintFacts& facts,
                           std::vector<urd::Store<urd::set<urd::index<formalism::Object>>>>& domains)
{
    auto read = std::vector<std::uint32_t>();
    auto outside = false;
    for (const auto literal : condition.template literals<formalism::StaticTag>())
        read_positions(literal.atom(), depth, count, read, outside);
    if (outside || read.empty() || std::ranges::any_of(read, [&](std::uint32_t position) { return position != read.front(); }))
        return;
    const auto position = read.front();
    restrict_domain(domains[position - depth],
                    [&](urd::index<formalism::Object> object)
                    {
                        return !std::ranges::all_of(condition.template literals<formalism::StaticTag>(),
                                                    [&](auto literal) { return holds_with(literal, position, object, facts).value_or(false); });
                    });
}

void insert_domains(formalism::ConstraintView<LiftedTag> constraint,
                    std::uint32_t depth,
                    const ConstraintFacts& facts,
                    const formalism::Repository& repository,
                    ConstraintDomainMap& out);

/// Adds `objects` to the domain of `variable` in `out` (a variable bound twice: their union).
void unite_domain(ConstraintDomainMap& out, urd::index<formalism::Variable> variable, urd::Store<urd::set<urd::index<formalism::Object>>> objects)
{
    auto& domain = out.try_emplace(variable).first->second;
    objects.insert(domain.objects.begin(), domain.objects.end());
    domain.objects.assign(objects.begin(), objects.end());
    std::ranges::sort(domain.objects);
}

/// A quantifier: its variables over the universe, each restricted by the guards that read it (forall: those that verify,
/// exists: those that falsify), then its operand's quantifiers.
template<formalism::QuantifiedConstraintOperator O>
void insert_domains(formalism::QuantifiedConstraintView<LiftedTag, O> record,
                    std::uint32_t depth,
                    const ConstraintFacts& facts,
                    const formalism::Repository& repository,
                    ConstraintDomainMap& out)
{
    const auto variables = record.variables();
    const auto count = static_cast<std::uint32_t>(variables.size());
    const auto guards = guards_of(record.operand(), depth + count, repository);
    auto domains = std::vector<urd::Store<urd::set<urd::index<formalism::Object>>>>(count, facts.universe);
    for (const auto& guard : std::same_as<O, formalism::ForallTag> ? guards.verify : guards.falsify)
        std::visit(
            [&]<typename R>(urd::index<R> index)
            {
                if constexpr (std::same_as<R, formalism::ConjunctiveCondition<LiftedTag>>)
                    restrict_by_condition(repository.view(index), depth, count, facts, domains);
                else
                    restrict_by_literal(repository.view(index), depth, count, facts, domains);
            },
            guard);
    for (std::uint32_t i = 0; i < count; ++i)
        unite_domain(out, variables[i].index(), std::move(domains[i]));
    insert_domains(record.operand(), depth + count, facts, repository, out);
}

/// Any other record: its operands'.
template<typename R>
void insert_domains(urd::index_view<R, formalism::Repository> record,
                    std::uint32_t depth,
                    const ConstraintFacts& facts,
                    const formalism::Repository& repository,
                    ConstraintDomainMap& out)
{
    urd::for_each_child<formalism::ConstraintTypes<LiftedTag>, R>(record,
                                                                  [&](const auto& child) { insert_domains(child, depth, facts, repository, out); });
}

void insert_domains(formalism::ConstraintView<LiftedTag> constraint,
                    std::uint32_t depth,
                    const ConstraintFacts& facts,
                    const formalism::Repository& repository,
                    ConstraintDomainMap& out)
{
    std::visit([&](const auto& record) { insert_domains(record, depth, facts, repository, out); }, constraint);
}
}

void insert_constraint_domains(formalism::ConstraintView<LiftedTag> constraint, std::uint32_t width, const ConstraintFacts& facts, ConstraintDomainMap& out)
{
    const auto& repository = std::visit([](const auto& record) -> const formalism::Repository& { return record.context(); }, constraint);
    insert_domains(constraint, width, facts, repository, out);
}
}
