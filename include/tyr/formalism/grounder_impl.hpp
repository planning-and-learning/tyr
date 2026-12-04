// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_GROUNDER_IMPL_HPP_
#define TYR_FORMALISM_GROUNDER_IMPL_HPP_

// The definitions of grounder.hpp's templates (brokkr's template rule T2): only src/formalism/grounder.cpp, which
// instantiates them for every fact and operator kind, includes them (and grounder.hpp under TYR_HEADER_INSTANTIATION).

#include "tyr/formalism/canonicalization.hpp"
#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/grounder.hpp"
#include "tyr/formalism/repository.hpp"

#include <optional>
#include <utility>

namespace tyr::formalism
{

namespace detail
{
/// A row's builder holding what the context's binding grounds an atom to: its predicate and its terms' values. It is
/// inserted (ground) or looked up (try_ground).
template<FactKind F>
urd::handle<urd::builder<ygg::Row<Predicate<F>>, Repository>> bound_row(AtomView<LiftedTag, F> element, GroundingContext<Builder, Repository>& context)
{
    auto binding = checkout<ygg::Row<Predicate<F>>>(context.builder());
    binding->relation = element.predicate();
    ground(element.terms(), context, binding->values);
    return binding;
}

/// Likewise for a function term: its function and its terms' values.
template<FactKind F>
urd::handle<urd::builder<ygg::Row<Function<F>>, Repository>> bound_row(FunctionTermView<LiftedTag, F> element, GroundingContext<Builder, Repository>& context)
{
    auto binding = checkout<ygg::Row<Function<F>>>(context.builder());
    binding->relation = element.function();
    ground(element.terms(), context, binding->values);
    return binding;
}
}  // namespace detail

template<FactKind F>
std::pair<PredicateRowKey<F>, bool> ground_row(AtomView<LiftedTag, F> element, GroundingContext<Builder, Repository>& context)
{
    const auto [row, created] = context.destination().insert(*detail::bound_row(element, context), context.builder());
    return { row.index(), created };
}

template<FactKind F>
std::pair<PredicateRowView<F>, bool> ground_binding(AtomView<LiftedTag, F> element, GroundingContext<Builder, Repository>& context)
{
    const auto [key, created] = ground_row(element, context);
    return { context.destination().view(key), created };
}

template<FactKind F>
std::pair<FunctionRowView<F>, bool> ground_binding(FunctionTermView<LiftedTag, F> element, GroundingContext<Builder, Repository>& context)
{ return context.destination().insert(*detail::bound_row(element, context), context.builder()); }

template<FactKind T>
std::pair<FunctionTermView<GroundTag, T>, bool> ground(FunctionTermView<LiftedTag, T> element, GroundingContext<Builder, Repository>& context)
{
    auto fterm = checkout<FunctionTerm<GroundTag, T>>(context.builder());

    fterm->row = ground_binding(element, context).first;

    return context.destination().insert(*fterm, context.builder());
}

template<OperatorKind O>
std::pair<BinaryOperatorView<GroundTag, O>, bool> ground(BinaryOperatorView<LiftedTag, O> element, GroundingContext<Builder, Repository>& context)
{
    auto binary = checkout<BinaryOperator<GroundTag, O>>(context.builder());

    binary->operation = element.operation();
    urd::assign(binary->left_operand, ground(element.left_operand(), context));
    urd::assign(binary->right_operand, ground(element.right_operand(), context));

    return context.destination().insert(*binary, context.builder());
}

template<FactKind T>
std::pair<AtomView<GroundTag, T>, bool> ground(AtomView<LiftedTag, T> element, GroundingContext<Builder, Repository>& context)
{
    auto atom = checkout<Atom<GroundTag, T>>(context.builder());

    atom->row = ground_row(element, context).first;

    return context.destination().insert(*atom, context.builder());
}

template<FactKind T>
std::pair<LiteralView<GroundTag, T>, bool> ground(LiteralView<LiftedTag, T> element, GroundingContext<Builder, Repository>& context)
{
    auto ground_literal = checkout<Literal<GroundTag, T>>(context.builder());

    ground_literal->polarity = element.polarity();
    ground_literal->atom = ground(element.atom(), context).first;

    return context.destination().insert(*ground_literal, context.builder());
}

template<FactKind T>
std::pair<NumericEffectView<GroundTag, T>, bool> ground(NumericEffectView<LiftedTag, T> element, GroundingContext<Builder, Repository>& context)
{
    auto numeric_effect = checkout<NumericEffect<GroundTag, T>>(context.builder());

    numeric_effect->operation = element.operation();
    numeric_effect->fterm = ground(element.fterm(), context).first;
    urd::assign(numeric_effect->fexpr, ground(element.fexpr(), context));

    return context.destination().insert(*numeric_effect, context.builder());
}

/**
 * try_ground
 */
template<FactKind F>
std::optional<FunctionRowView<F>> try_ground_binding(FunctionTermView<LiftedTag, F> element, GroundingContext<Builder, Repository>& context)
{ return context.destination().find(*detail::bound_row(element, context), context.builder()); }

template<FactKind F>
std::optional<PredicateRowView<F>> try_ground_binding(AtomView<LiftedTag, F> element, GroundingContext<Builder, Repository>& context)
{ return context.destination().find(*detail::bound_row(element, context), context.builder()); }

template<FactKind T>
std::optional<FunctionTermView<GroundTag, T>> try_ground(FunctionTermView<LiftedTag, T> element, GroundingContext<Builder, Repository>& context)
{
    const auto binding_or_nullopt = try_ground_binding(element, context);
    if (!binding_or_nullopt.has_value())
        return std::nullopt;

    auto fterm = checkout<FunctionTerm<GroundTag, T>>(context.builder());

    fterm->row = *binding_or_nullopt;

    return context.destination().find(*fterm, context.builder());
}

template<FactKind T>
std::optional<AtomView<GroundTag, T>> try_ground(AtomView<LiftedTag, T> element, GroundingContext<Builder, Repository>& context)
{
    const auto binding_or_nullopt = try_ground_binding(element, context);
    if (!binding_or_nullopt.has_value())
        return std::nullopt;

    auto atom = checkout<Atom<GroundTag, T>>(context.builder());

    atom->row = *binding_or_nullopt;

    return context.destination().find(*atom, context.builder());
}

}

#endif
