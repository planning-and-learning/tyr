// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "proof.hpp"

#include "constraints.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/invariant_builder.hpp"
#include "tyr/formalism/unification/apply_substitution.hpp"
#include "tyr/formalism/unification/substitution.hpp"
#include "utils.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <optional>
#include <type_traits>
#include <urd/elements/clone.hpp>
#include <urd/elements/data.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>

namespace tyr::formalism::invariant
{

namespace
{
/// The literals of a conjunction, each an atom and its polarity, by fact kind: what the proofs require to be satisfiable
/// or entailed.
struct Conjunction
{
    urd::Store<urd::sequence<std::pair<AtomBuilder<StaticTag>, bool>>> static_literals;
    urd::Store<urd::sequence<std::pair<AtomBuilder<FluentTag>, bool>>> fluent_literals;
    urd::Store<urd::sequence<std::pair<AtomBuilder<DerivedTag>, bool>>> derived_literals;
};

/// The literals of `condition` appended, each atom renamed by `sigma` where one is given.
template<FactKind T>
void append_literals(urd::Store<urd::sequence<std::pair<AtomBuilder<T>, bool>>>& out,
                     ConjunctiveConditionView<LiftedTag> condition,
                     const unification::SubstitutionFunction<Term>* sigma)
{
    for (const auto literal : condition.template literals<T>())
    {
        auto atom = atom_builder(literal.atom());
        if (sigma != nullptr)
            atom = unification::apply_substitution(atom, *sigma);
        out.emplace_back(std::move(atom), literal.polarity());
    }
}

void append_condition(Conjunction& conjunction, ConjunctiveConditionView<LiftedTag> condition, const unification::SubstitutionFunction<Term>* sigma)
{
    append_literals(conjunction.static_literals, condition, sigma);
    append_literals(conjunction.fluent_literals, condition, sigma);
    append_literals(conjunction.derived_literals, condition, sigma);
}

void ensure_conjunction_sat(ConstraintSystem& system, const Conjunction& conjunction, const Repository& repository)
{
    ensure_literals_sat(system, conjunction.static_literals, repository);
    ensure_literals_sat(system, conjunction.fluent_literals, repository);
    ensure_literals_sat(system, conjunction.derived_literals, repository);
}

/// Renames the effect's own variables (after its action's `num_parent_variables`) to `fresh_base`, `fresh_base` + 1, ...
unification::SubstitutionFunction<Term>
make_effect_alpha_renaming(ConditionalEffectView<LiftedTag> effect, std::size_t num_parent_variables, std::size_t fresh_base)
{
    const std::size_t num_variables = effect.arity();
    auto sigma = unification::SubstitutionFunction<Term>::from_range(ParameterPosition { static_cast<ygg::uint_t>(num_parent_variables) }, num_variables);

    for (std::size_t i = 0; i < num_variables; ++i)
    {
        [[maybe_unused]] const auto inserted = sigma.assign(ParameterPosition { static_cast<ygg::uint_t>(num_parent_variables + i) },
                                                            Term(ParameterPosition { static_cast<ygg::uint_t>(fresh_base + i) }));
        assert(inserted);
    }

    return sigma;
}

/// Whether effects at `first` and `second` never happen together: their paths part at one choice (equal steps up to a
/// step with the same choice and another outcome).
bool in_other_outcomes(OutcomePath first, OutcomePath second)
{
    for (std::size_t i = 0; i < first.size() && i < second.size(); ++i)
    {
        if (first[i] == second[i])
            continue;
        return first[i].choice == second[i].choice;
    }
    return false;
}

/// Whether an effect at `path` happens whenever one at `other` does: its path is a prefix of the other's (every outcome
/// it depends on is one the other depends on).
bool happens_with(OutcomePath path, OutcomePath other) { return path.size() <= other.size() && std::ranges::equal(path, other.first(path.size())); }

/// An atom an effect adds or deletes, with its effect.
struct EffectAtomRef
{
    ConditionalEffectView<LiftedTag> effect;
    urd::Store<urd::sequence<OutcomeStep>> path;  ///< where the effect is in the action (empty: one of the action's own effects)
    AtomBuilder<FluentTag> atom;
};

/// The atoms of the candidate's predicates that the action adds (or deletes: an overridden delete deletes nothing).
template<EnvironmentTag E>
urd::Store<urd::sequence<EffectAtomRef>>
collect_relevant_effect_atoms(ActionView<LiftedTag, E> op, const urd::builder<Invariant, Repository>& inv, bool polarity)
{
    auto result = urd::Store<urd::sequence<EffectAtomRef>>();

    const auto visit_effect = [&](ConditionalEffectView<LiftedTag> effect, OutcomePath path)
    {
        for (const auto literal : effect.effect().literals())
        {
            if (literal.polarity() != polarity || (!polarity && is_overridden_delete(effect, literal)))
                continue;

            auto atom = atom_builder(literal.atom());
            if (has_predicate(inv, predicate_of(atom)))
                result.push_back(EffectAtomRef { effect, urd::Store<urd::sequence<OutcomeStep>>(path.begin(), path.end()), std::move(atom) });
        }
    };
    for_each_effect(op, visit_effect);

    return result;
}

template<EnvironmentTag E>
std::size_t max_num_effect_variables(ActionView<LiftedTag, E> op)
{
    std::size_t result = 0;
    const auto visit_effect = [&](ConditionalEffectView<LiftedTag> effect) { result = std::max(result, static_cast<std::size_t>(effect.arity())); };
    formalism::for_each_effect(op, [&](auto effect, formalism::OutcomePath /*path*/) { visit_effect(effect); });
    return result;
}

/// What holds when the action applies: its precondition, and where it is the end of `ending` the over-all condition of
/// `ending` too (it holds until the end applies) and the static literals of its start.
template<EnvironmentTag E>
void append_precondition(Conjunction& conjunction, ActionView<LiftedTag, E> op, std::type_identity_t<std::optional<DurativeActionView<LiftedTag, E>>> ending)
{
    append_condition(conjunction, op.condition(), nullptr);
    if (ending.has_value())
    {
        append_condition(conjunction, ending->over_all(), nullptr);
        // Static facts never change: what the start required of them still holds at the end.
        append_literals(conjunction.static_literals, ending->start().condition(), nullptr);
    }
}

/// What holds when the action applies and the add effect adds something new: the precondition, the add effect's condition
/// and the added atom being false (Helmert 2009, Fig. 7: o'.precond ∧ e.cond ∧ ¬e.atom).
template<EnvironmentTag E>
Conjunction build_add_effect_produced(ActionView<LiftedTag, E> op,
                                      std::type_identity_t<std::optional<DurativeActionView<LiftedTag, E>>> ending,
                                      ConditionalEffectView<LiftedTag> add_effect,
                                      const AtomBuilder<FluentTag>& add_atom)
{
    auto produced = Conjunction();
    append_precondition(produced, op, ending);
    append_condition(produced, add_effect.condition(), nullptr);
    produced.fluent_literals.emplace_back(urd::clone(add_atom), false);
    return produced;
}

/// Requires each literal of `required` to equal some literal of the same predicate and sign in `produced`; false if one
/// has no candidate.
template<FactKind T>
bool add_entailment(ConstraintSystem& system,
                    const urd::Store<urd::sequence<std::pair<AtomBuilder<T>, bool>>>& required,
                    const urd::Store<urd::sequence<std::pair<AtomBuilder<T>, bool>>>& produced)
{
    for (const auto& [lit_atom, lit_polarity] : required)
    {
        urd::Store<urd::sequence<EqualityConjunction>> possibilities;

        for (const auto& [match_atom, match_polarity] : produced)
        {
            if (match_polarity != lit_polarity || predicate_of(match_atom) != predicate_of(lit_atom))
                continue;

            urd::Store<urd::sequence<std::pair<ConstraintTerm, ConstraintTerm>>> eqs;
            eqs.reserve(lit_atom.terms.size());

            for (size_t i = 0; i < lit_atom.terms.size(); ++i)
                eqs.emplace_back(make_constraint_term(term_of(lit_atom.terms[i])), make_constraint_term(term_of(match_atom.terms[i])));

            possibilities.emplace_back(std::move(eqs));
        }

        if (possibilities.empty())
            return false;

        system.add_equality_DNF(std::move(possibilities));
    }

    return true;
}

template<EnvironmentTag E>
ConstraintSystem make_param_system(ActionView<LiftedTag, E> op, ConditionalEffectView<LiftedTag> add_effect, const EqualityConjunction& add_cover)
{
    ConstraintSystem param_system;
    const auto& representative = add_cover.representative();

    const auto representative_of = [&](const ConstraintTerm& term) -> ConstraintTerm
    {
        const auto it = representative.find(term);
        return (it != representative.end()) ? it->second : term;
    };

    urd::Store<urd::sequence<ParameterPosition>> params;
    const std::size_t num_op_variables = op.arity();
    params.reserve(num_op_variables + add_effect.arity());

    for (size_t i = 0; i < num_op_variables; ++i)
        params.emplace_back(i);

    for (size_t i = 0; i < add_effect.arity(); ++i)
        params.emplace_back(num_op_variables + i);

    for (const auto param : params)
    {
        const auto term = make_constraint_term(param);
        const auto repr = representative_of(term);

        if (std::holds_alternative<InvariantParameter>(repr) || std::holds_alternative<VariableTerm>(repr))
        {
            param_system.add_not_constant(term);
        }
    }

    for (size_t i = 0; i < params.size(); ++i)
    {
        for (size_t j = i + 1; j < params.size(); ++j)
        {
            const auto t1 = make_constraint_term(params[i]);
            const auto t2 = make_constraint_term(params[j]);

            const auto r1 = representative_of(t1);
            const auto r2 = representative_of(t2);

            if (r1 != r2)
                param_system.add_inequality_disjunction(InequalityDisjunction({ { t1, t2 } }));
        }
    }

    return param_system;
}

/// The delete effect's condition and the deleted atom entailed by `produced`: every required literal equals some literal of
/// the same predicate and sign in it.
std::optional<ConstraintSystem> make_entailment_system(const Conjunction& del_condition, const AtomBuilder<FluentTag>& del_atom, const Conjunction& produced)
{
    ConstraintSystem system;

    auto del_fluent_required = urd::clone(del_condition.fluent_literals);
    del_fluent_required.emplace_back(urd::clone(del_atom), true);

    if (!add_entailment(system, del_condition.static_literals, produced.static_literals)
        || !add_entailment(system, del_fluent_required, produced.fluent_literals)
        || !add_entailment(system, del_condition.derived_literals, produced.derived_literals))
        return std::nullopt;
    return system;
}

/// The delete effect balances the add effect if its condition and the deleted atom are entailed by what produced the add
/// (make_entailment_system), and it deletes another atom.
std::optional<ConstraintSystem> make_balance_system(const AtomBuilder<FluentTag>& add_atom,
                                                    const Conjunction& del_condition,
                                                    const AtomBuilder<FluentTag>& del_atom,
                                                    const Conjunction& produced)
{
    auto system = make_entailment_system(del_condition, del_atom, produced);
    if (system.has_value())
        ensure_inequality(*system, add_atom, del_atom);
    return system;
}

/// Whether one application of the action can add two atoms of one instance of the candidate (`ending`: the durative
/// action whose end `op` is, if it is one).
template<EnvironmentTag E>
bool is_operator_too_heavy(ActionView<LiftedTag, E> op,
                           std::type_identity_t<std::optional<DurativeActionView<LiftedTag, E>>> ending,
                           const urd::builder<Invariant, Repository>& inv)
{
    const auto add_effects = collect_relevant_effect_atoms(op, inv, true);
    const std::size_t num_op_variables = op.arity();

    const std::size_t fresh_base_lhs = num_op_variables;
    const std::size_t fresh_base_rhs = num_op_variables + max_num_effect_variables(op) + 1;

    for (std::size_t i = 0; i < add_effects.size(); ++i)
    {
        // An effect with its own variables is also paired with a fresh copy of itself: two of its instantiations can add
        // two atoms of one instance (Helmert 2009, Fig. 7: duplicate quantified effects).
        const auto first_partner = (add_effects[i].effect.arity() > 0) ? i : i + 1;
        for (std::size_t j = first_partner; j < add_effects.size(); ++j)
        {
            const auto& eff1 = add_effects[i];
            const auto& eff2 = add_effects[j];

            // Nature picks one outcome of a choice: effects of two outcomes of it never happen together.
            if (in_other_outcomes(eff1.path, eff2.path))
                continue;

            const auto lhs_sigma = make_effect_alpha_renaming(eff1.effect, num_op_variables, fresh_base_lhs);
            const auto rhs_sigma = make_effect_alpha_renaming(eff2.effect, num_op_variables, fresh_base_rhs);

            auto lhs_atom = unification::apply_substitution(eff1.atom, lhs_sigma);
            auto rhs_atom = unification::apply_substitution(eff2.atom, rhs_sigma);

            const auto* lhs_pattern = find_part(inv, predicate_of(lhs_atom));
            const auto* rhs_pattern = find_part(inv, predicate_of(rhs_atom));

            if (lhs_pattern == nullptr || rhs_pattern == nullptr)
                continue;

            ConstraintSystem system;
            ensure_inequality(system, lhs_atom, rhs_atom);
            ensure_cover(system, *lhs_pattern, lhs_atom, inv);
            ensure_cover(system, *rhs_pattern, rhs_atom, inv);

            auto conjunction = Conjunction();
            append_precondition(conjunction, op, ending);
            append_condition(conjunction, eff1.effect.condition(), &lhs_sigma);
            append_condition(conjunction, eff2.effect.condition(), &rhs_sigma);
            conjunction.fluent_literals.emplace_back(std::move(lhs_atom), false);
            conjunction.fluent_literals.emplace_back(std::move(rhs_atom), false);

            ensure_conjunction_sat(system, conjunction, op.context());

            if (system.is_solvable())
                return true;
        }
    }

    return false;
}

/// Whether the add effect's atom can be added without some delete effect of the action deleting an atom of the same
/// instance of the candidate. The add effect is at `path` in the action; a delete balances it only if it happens whenever
/// the add does: its path is a prefix of the add's (nature picks one outcome per choice, a delete in another one may not
/// happen).
///
/// Where `op` is the end of `ending`, a delete of its start balances the add too if the start's condition entails its atom
/// and the start adds no atom of the candidate: the started action holds the deleted atom's weight until it ends, whatever
/// happens in between (counting each open instance, a reachable state's weight stays at most one). That atom may be the
/// added one (a lock released at the end).
template<EnvironmentTag E>
bool is_add_effect_unbalanced(ActionView<LiftedTag, E> op,
                              std::type_identity_t<std::optional<DurativeActionView<LiftedTag, E>>> ending,
                              ConditionalEffectView<LiftedTag> add_effect,
                              OutcomePath path,
                              const AtomBuilder<FluentTag>& add_atom,
                              const urd::builder<Invariant, Repository>& inv)
{
    const auto* add_pattern = find_part(inv, predicate_of(add_atom));
    if (add_pattern == nullptr)
        return true;

    const auto add_cover = make_cover_equality_conjunction(*add_pattern, add_atom, inv);

    auto param_system = make_param_system(op, add_effect, add_cover);
    const auto produced = build_add_effect_produced(op, ending, add_effect, add_atom);

    const auto del_effects = collect_relevant_effect_atoms(op, inv, false);

    // A delete effect's own variables are renamed past every effect's local range, also within the add's effect, and stay
    // free in the constraint system: Fast Downward flattens effects into one per literal, each with its own variables,
    // and a universal delete balances the add if some instantiation of it is entailed.
    const std::size_t num_op_variables = op.arity();
    const std::size_t fresh_base = num_op_variables + max_num_effect_variables(op);

    for (const auto& del_ref : del_effects)
    {
        const auto* del_pattern = find_part(inv, predicate_of(del_ref.atom));
        if (del_pattern == nullptr || !happens_with(del_ref.path, path))
            continue;

        const auto sigma = make_effect_alpha_renaming(del_ref.effect, num_op_variables, fresh_base);
        const auto del_atom = unification::apply_substitution(del_ref.atom, sigma);
        auto del_condition = Conjunction();
        append_condition(del_condition, del_ref.effect.condition(), &sigma);

        auto balance_system = make_balance_system(add_atom, del_condition, del_atom, produced);
        if (!balance_system.has_value())
            continue;

        ConstraintSystem system;
        system.add_equality_conjunction(add_cover);
        ensure_cover(system, *del_pattern, del_atom, inv);
        system.extend(*balance_system);
        system.extend(param_system);

        if (system.is_solvable())
            return false;
    }

    if (!ending.has_value())
        return true;
    const auto start = ending->start();
    if (!collect_relevant_effect_atoms(start, inv, true).empty())
        return true;
    auto start_condition = Conjunction();
    append_condition(start_condition, start.condition(), nullptr);
    const std::size_t start_fresh_base = num_op_variables + std::max(max_num_effect_variables(op), max_num_effect_variables(start));
    for (const auto& del_ref : collect_relevant_effect_atoms(start, inv, false))
    {
        // A delete in one outcome of the start's choices may not happen.
        const auto* del_pattern = find_part(inv, predicate_of(del_ref.atom));
        if (del_pattern == nullptr || !del_ref.path.empty())
            continue;

        const auto sigma = make_effect_alpha_renaming(del_ref.effect, num_op_variables, start_fresh_base);
        const auto del_atom = unification::apply_substitution(del_ref.atom, sigma);
        auto del_condition = Conjunction();
        append_condition(del_condition, del_ref.effect.condition(), &sigma);

        auto entailment_system = make_entailment_system(del_condition, del_atom, start_condition);
        if (!entailment_system.has_value())
            continue;

        ConstraintSystem system;
        system.add_equality_conjunction(add_cover);
        ensure_cover(system, *del_pattern, del_atom, inv);
        system.extend(*entailment_system);
        system.extend(param_system);

        if (system.is_solvable())
            return false;
    }

    return true;
}

/// The threat of the candidate in `op` (of the `op_index`-th action; `ending`: the durative action whose end `op` is, if it
/// is one), or why it fails there; none if `op` keeps it.
template<EnvironmentTag E>
std::optional<ProofResult> check_part(std::size_t op_index,
                                      ActionView<LiftedTag, E> op,
                                      std::type_identity_t<std::optional<DurativeActionView<LiftedTag, E>>> ending,
                                      const urd::builder<Invariant, Repository>& inv)
{
    if (is_operator_too_heavy(op, ending, inv))
        return ProofResult { ProofStatus::TooHeavy, std::nullopt };

    auto threat = std::optional<Threat> {};
    const auto visit_effect = [&](ConditionalEffectView<LiftedTag> effect, OutcomePath path)
    {
        const auto literals = effect.effect().literals();
        for (std::size_t literal_index = 0; literal_index < literals.size() && !threat; ++literal_index)
        {
            const auto literal = literals[static_cast<std::ptrdiff_t>(literal_index)];
            if (!literal.polarity())
                continue;

            const auto add_atom = atom_builder(literal.atom());
            if (!has_predicate(inv, predicate_of(add_atom)))
                continue;

            if (is_add_effect_unbalanced(op, ending, effect, path, add_atom, inv))
                threat = Threat { op_index, effect, literal_index };
        }
    };
    for_each_effect(op, visit_effect);
    if (threat)
        return ProofResult { ProofStatus::UnbalancedAddEffect, threat };
    return std::nullopt;
}

/// The first add of a candidate's atom by a timed effect of the durative action (of the `op_index`-th action): nothing
/// balances it. None if there is none.
template<EnvironmentTag E>
std::optional<Threat> timed_add_threat(std::size_t op_index, DurativeActionView<LiftedTag, E> durative_action, const urd::builder<Invariant, Repository>& inv)
{
    for (const auto timed : durative_action.timed_effects())
    {
        const auto literals = timed.effect().effect().literals();
        for (std::size_t literal_index = 0; literal_index < literals.size(); ++literal_index)
        {
            const auto literal = literals[static_cast<std::ptrdiff_t>(literal_index)];
            if (literal.polarity() && has_predicate(inv, literal.atom().predicate().index()))
                return Threat { op_index, timed.effect(), literal_index };
        }
    }
    return std::nullopt;
}
}  // namespace

bool is_overridden_delete(ConditionalEffectView<LiftedTag> effect, LiteralView<LiftedTag, FluentTag> literal)
{
    if (literal.polarity())
        return false;
    const auto literals = effect.effect().literals();
    return std::ranges::any_of(literals, [&](const auto other) { return other.polarity() && other.atom().index() == literal.atom().index(); });
}

namespace
{

/// The result of checking the instantaneous action `action` (whole) against `inv`: none where it keeps it.
template<InstantaneousActionRecordView V>
std::optional<ProofResult> check_snap_actions(std::size_t op_index, V action, const urd::builder<Invariant, Repository>& inv)
{ return check_part(op_index, action, std::nullopt, inv); }

/// The result of checking the durative action `action` against `inv`, as its start and then its end (snap actions), then
/// its timed adds: none where it keeps it.
template<DurativeActionRecordView V>
std::optional<ProofResult> check_snap_actions(std::size_t op_index, V action, const urd::builder<Invariant, Repository>& inv)
{
    if (auto result = check_part(op_index, action.start(), std::nullopt, inv))
        return result;
    if (auto result = check_part(op_index, action.end(), action, inv))
        return result;
    if (auto threat = timed_add_threat(op_index, action, inv))
        return ProofResult { ProofStatus::UnbalancedAddEffect, threat };
    return std::nullopt;
}

}  // namespace

ProofResult prove_invariant(const urd::builder<Invariant, Repository>& inv, const urd::Store<urd::sequence<ActionVariantView<LiftedTag>>>& ops)
{
    // An instantaneous action is checked whole, a durative action as its start and then its end (snap actions): an end
    // applies with its over-all condition holding, and is balanced by its start's deletes too (is_add_effect_unbalanced).
    for (std::size_t op_index = 0; op_index < ops.size(); ++op_index)
    {
        const auto result = std::visit([&](auto concrete) { return check_snap_actions(op_index, concrete, inv); }, ops[op_index].variant());
        if (result)
            return *result;
    }

    return { ProofStatus::Proven, std::nullopt };
}

}  // namespace tyr::formalism::invariant
