// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "constraint_domains.hpp"

#include "tyr/formalism/atom_view.hpp"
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
using GuardSet = urd::Store<urd::set<urd::index<formalism::Atom<LiftedTag, formalism::DerivedTag>>>>;

/// The guards of a formula: the derived atoms each of which alone, never holding, makes it false (`falsify`) or true
/// (`verify`) in every trajectory.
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
    for (const auto atom : left)
        if (right.contains(atom))
            result.insert(atom);
    return result;
}

/// Whether a derived atom reads a position from `first` on (a variable of a quantifier there or deeper).
bool reads_from(formalism::AtomView<LiftedTag, formalism::DerivedTag> atom, std::uint32_t first)
{
    for (const auto term : atom.terms())
        if (const auto* parameter = std::get_if<formalism::ParameterPosition>(&term); parameter != nullptr && parameter->value >= first)
            return true;
    return false;
}

/**
 * The guards of a formula whose free variables are its `depth` first positions: one function per record, the formula's
 * top-level visit choosing it.
 */

Guards guards_of(formalism::ConstraintView<LiftedTag> constraint, std::uint32_t depth, const formalism::Repository& repository);

/// An operator that only its operand never holding decides: false then (its operand's falsifying guards).
Guards falsifying(formalism::ConstraintView<LiftedTag> operand, std::uint32_t depth, const formalism::Repository& repository)
{ return Guards { guards_of(operand, depth, repository).falsify, {} }; }

/// An operator that only its operand always holding decides: true then (its operand's verifying guards).
Guards verifying(formalism::ConstraintView<LiftedTag> operand, std::uint32_t depth, const formalism::Repository& repository)
{ return Guards { {}, guards_of(operand, depth, repository).verify }; }

/// A state formula is false where its derived atom never holds.
Guards guards_of(formalism::StateConstraintView<LiftedTag> record, std::uint32_t /*depth*/, const formalism::Repository& /*repository*/)
{ return Guards { GuardSet { record.atom().index() }, {} }; }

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
    for (const auto atom : inner.falsify)
        if (!reads_from(repository.view(atom), depth))
            result.falsify.insert(atom);
    for (const auto atom : inner.verify)
        if (!reads_from(repository.view(atom), depth))
            result.verify.insert(atom);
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

void insert_domains(formalism::ConstraintView<LiftedTag> constraint,
                    std::uint32_t depth,
                    const TmpPredicateDomainMap<formalism::DerivedTag>& derived_predicate_domains,
                    const urd::Store<urd::set<urd::index<formalism::Object>>>& universe,
                    const formalism::Repository& repository,
                    ConstraintDomainMap& out);

/// Removes from `domain` the objects outside the predicate domain `predicate_domain` (a guard's at the position the
/// variable is read).
void restrict_domain(urd::Store<urd::set<urd::index<formalism::Object>>>& domain, const TmpVariableDomain& predicate_domain)
{
    auto kept = urd::Store<urd::set<urd::index<formalism::Object>>> {};
    for (const auto object : domain)
        if (predicate_domain.objects.contains(object))
            kept.insert(object);
    domain = std::move(kept);
}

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
                    const TmpPredicateDomainMap<formalism::DerivedTag>& derived_predicate_domains,
                    const urd::Store<urd::set<urd::index<formalism::Object>>>& universe,
                    const formalism::Repository& repository,
                    ConstraintDomainMap& out)
{
    const auto variables = record.variables();
    const auto count = static_cast<std::uint32_t>(variables.size());
    const auto guards = guards_of(record.operand(), depth + count, repository);
    auto domains = std::vector<urd::Store<urd::set<urd::index<formalism::Object>>>>(count, universe);
    for (const auto index : std::same_as<O, formalism::ForallTag> ? guards.verify : guards.falsify)
    {
        const auto atom = repository.view(index);
        const auto& predicate_domains = derived_predicate_domains.at(atom.predicate().index());
        auto position = std::size_t { 0 };
        for (const auto term : atom.terms())
        {
            if (const auto* parameter = std::get_if<formalism::ParameterPosition>(&term);
                parameter != nullptr && parameter->value >= depth && parameter->value < depth + count)
                restrict_domain(domains[parameter->value - depth], predicate_domains[position]);
            ++position;
        }
    }
    for (std::uint32_t i = 0; i < count; ++i)
        unite_domain(out, variables[i].index(), std::move(domains[i]));
    insert_domains(record.operand(), depth + count, derived_predicate_domains, universe, repository, out);
}

/// Any other record: its operands'.
template<typename R>
void insert_domains(urd::index_view<R, formalism::Repository> record,
                    std::uint32_t depth,
                    const TmpPredicateDomainMap<formalism::DerivedTag>& derived_predicate_domains,
                    const urd::Store<urd::set<urd::index<formalism::Object>>>& universe,
                    const formalism::Repository& repository,
                    ConstraintDomainMap& out)
{
    urd::for_each_child<formalism::ConstraintTypes<LiftedTag>, R>(
        record,
        [&](const auto& child) { insert_domains(child, depth, derived_predicate_domains, universe, repository, out); });
}

void insert_domains(formalism::ConstraintView<LiftedTag> constraint,
                    std::uint32_t depth,
                    const TmpPredicateDomainMap<formalism::DerivedTag>& derived_predicate_domains,
                    const urd::Store<urd::set<urd::index<formalism::Object>>>& universe,
                    const formalism::Repository& repository,
                    ConstraintDomainMap& out)
{
    std::visit([&](const auto& record) { insert_domains(record, depth, derived_predicate_domains, universe, repository, out); }, constraint);
}
}

void insert_constraint_domains(formalism::ConstraintView<LiftedTag> constraint,
                               std::uint32_t width,
                               const TmpPredicateDomainMap<formalism::DerivedTag>& derived_predicate_domains,
                               const urd::Store<urd::set<urd::index<formalism::Object>>>& universe,
                               ConstraintDomainMap& out)
{
    const auto& repository = std::visit([](const auto& record) -> const formalism::Repository& { return record.context(); }, constraint);
    insert_domains(constraint, width, derived_predicate_domains, universe, repository, out);
}
}
