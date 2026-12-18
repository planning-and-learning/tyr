// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "common.hpp"

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{

urd::flat_string create_applicability_name(formalism::ActionVariantView<LiftedTag> action)
{ return urd::flat_string { std::string { "@" } + action.name().str() + std::string("_") + std::to_string(action.index().value) }; }

urd::flat_string create_triggered_name(formalism::ActionVariantView<LiftedTag> action, formalism::ConditionalEffectView<LiftedTag> cond_eff)
{ return urd::flat_string { create_applicability_name(action).str() + std::string("_") + std::to_string(cond_eff.index().value) }; }

std::pair<formalism::PredicateView<formalism::DerivedTag>, bool>
create_applicability_predicate(formalism::ActionVariantView<LiftedTag> action, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto predicate = formalism::checkout<formalism::Predicate<formalism::DerivedTag>>(context.builder());

    predicate->name = create_applicability_name(action);
    predicate->arity = action.arity();

    return context.destination().insert(*predicate, context.builder());
}

std::pair<formalism::AtomView<LiftedTag, formalism::DerivedTag>, bool>
create_applicability_atom(formalism::ActionVariantView<LiftedTag> action, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto atom = formalism::checkout<formalism::Atom<LiftedTag, formalism::DerivedTag>>(context.builder());

    const auto applicability_predicate = create_applicability_predicate(action, context).first;

    // Its terms are the action's variables, in order: they are its parameters.
    auto parameters = formalism::checkout<formalism::Parameters>(context.builder());
    for (const auto variable : formalism::condition_of(action).variables())
        urd::append(parameters->variables, variable);
    atom->parameters = context.destination().insert(*parameters, context.builder()).first;
    atom->predicate = applicability_predicate;
    for (ygg::uint_t i = 0; i < applicability_predicate.arity(); ++i)
        urd::assign(atom->terms.emplace_back(), formalism::Term(formalism::ParameterPosition(i)));

    return context.destination().insert(*atom, context.builder());
}

std::pair<formalism::PredicateView<formalism::DerivedTag>, bool>
create_applicability_predicate(formalism::AxiomView<LiftedTag> axiom, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto predicate = formalism::checkout<formalism::Predicate<formalism::DerivedTag>>(context.builder());

    predicate->name = create_applicability_name(axiom);
    predicate->arity = axiom.body().arity();

    return context.destination().insert(*predicate, context.builder());
}

std::pair<formalism::AtomView<LiftedTag, formalism::DerivedTag>, bool>
create_applicability_atom(formalism::AxiomView<LiftedTag> axiom, formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    auto atom = formalism::checkout<formalism::Atom<LiftedTag, formalism::DerivedTag>>(context.builder());

    const auto applicability_predicate = create_applicability_predicate(axiom, context).first;

    // Its terms are the axiom's variables, in order: they are its parameters.
    auto parameters = formalism::checkout<formalism::Parameters>(context.builder());
    for (const auto variable : axiom.body().variables())
        urd::append(parameters->variables, variable);
    atom->parameters = context.destination().insert(*parameters, context.builder()).first;
    atom->predicate = applicability_predicate;
    for (ygg::uint_t i = 0; i < applicability_predicate.arity(); ++i)
        urd::assign(atom->terms.emplace_back(), formalism::Term(formalism::ParameterPosition(i)));

    return context.destination().insert(*atom, context.builder());
}

namespace
{
/// A layer and the parent it stands on, held together.
struct Layer
{
    std::shared_ptr<const formalism::Repository> parent;
    formalism::Repository repository;

    explicit Layer(std::shared_ptr<const formalism::Repository> parent_) : parent(std::move(parent_)), repository(parent.get()) {}
};

/// Appends the records to `list`, asserting that each sits at the position of its index.
template<typename List, typename Range>
void append_dense(List& list, const Range& records)
{
    for (const auto record : records)
    {
        assert(record.index().value == list.size());
        urd::append(list, record);
    }
}
}

RunPredicates create_run_predicates(formalism::ActionVariantView<LiftedTag> action,
                                    formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    const auto create = [&](std::string_view prefix)
    {
        auto predicate = formalism::checkout<formalism::Predicate<formalism::FluentTag>>(context.builder());
        predicate->name = urd::flat_string { std::string { prefix } + action.name().str() + std::string("_") + std::to_string(action.index().value) };
        predicate->arity = action.arity();
        return context.destination().insert(*predicate, context.builder()).first;
    };
    return RunPredicates { create("@running_"), create("@ended_") };
}

formalism::RepositoryPtr layer_over(std::shared_ptr<const formalism::Repository> parent)
{
    auto layer = std::make_shared<Layer>(std::move(parent));
    return formalism::RepositoryPtr(layer, &layer->repository);
}

urd::flat_string create_applicability_name(formalism::AxiomView<LiftedTag> axiom)
{ return urd::flat_string { std::string { "@" } + axiom.head().predicate().name().str() + std::string("_") + std::to_string(axiom.index().value) }; }

std::optional<formalism::LiteralView<GroundTag, formalism::FluentTag>>
create_fact_literal(formalism::FDRFactView<formalism::FluentTag> fact,
                    bool polarity,
                    formalism::GroundingContext<formalism::Builder, formalism::Repository>& context)
{
    const auto atom = fact.atom();
    if (!atom.has_value())
        return std::nullopt;

    auto literal = formalism::checkout<formalism::Literal<GroundTag, formalism::FluentTag>>(context.builder());
    literal->polarity = polarity;
    literal->atom = *atom;
    return context.destination().insert(*literal, context.builder()).first;
}

template<TaskKind Kind>
void translate_task_symbols(formalism::TaskView<Kind> task, urd::builder<formalism::Program<Kind>, formalism::Repository>& program)
{
    append_dense(program.static_predicates, task.domain().template predicates<formalism::StaticTag>());
    append_dense(program.fluent_predicates, task.domain().template predicates<formalism::FluentTag>());
    append_dense(program.derived_predicates, task.domain().template predicates<formalism::DerivedTag>());
    append_dense(program.derived_predicates, task.derived_predicates());

    append_dense(program.static_functions, task.domain().template functions<formalism::StaticTag>());
    append_dense(program.fluent_functions, task.domain().template functions<formalism::FluentTag>());

    append_dense(program.objects, task.domain().constants());
    append_dense(program.objects, task.objects());

    for (const auto atom : task.template atoms<formalism::StaticTag>())
        urd::append(program.static_atoms, atom);
    for (const auto atom : task.template atoms<formalism::FluentTag>())
        urd::append(program.fluent_atoms, atom);
    // An atom a timed initial literal adds becomes true at its time, whatever the plan does: reachable as an initial one.
    for (const auto timed_literal : task.timed_literals())
        for (const auto fact : timed_literal.add_facts())
            if (const auto atom = fact.atom())
                urd::append(program.fluent_atoms, *atom);

    // Likewise an atom an outcome of a probabilistic initial effect adds (PPDDL): true in some initial state.
    for (const auto outcome : task.initial_outcomes())
        for (const auto literal : outcome.literals())
            if (literal.polarity())
                urd::append(program.fluent_atoms, literal.atom());

    // A function the domain does not declare (PPDDL's (reward), which a task's :rewards provides) only its metric reads.
    const auto declared = [&]<formalism::FactKind F>(formalism::FunctionTermValueView<GroundTag, F> value)
    {
        const auto functions = task.domain().template functions<F>();
        return std::ranges::any_of(functions, [&](const auto function) { return function.index() == value.fterm().function().index(); });
    };
    for (const auto fterm_value : task.template fterm_values<formalism::StaticTag>())
        if (declared(fterm_value))
            urd::append(program.static_fterm_values, fterm_value);
    for (const auto fterm_value : task.template fterm_values<formalism::FluentTag>())
        if (declared(fterm_value))
            urd::append(program.fluent_fterm_values, fterm_value);
    // A value only an initial outcome gives a function term: defined in some initial state.
    for (const auto outcome : task.initial_outcomes())
        for (const auto fterm_value : outcome.fterm_values())
            if (std::ranges::none_of(task.template fterm_values<formalism::FluentTag>(),
                                     [&](const auto value) { return value.fterm().index() == fterm_value.fterm().index(); }))
                urd::append(program.fluent_fterm_values, fterm_value);
}

template void translate_task_symbols(formalism::TaskView<LiftedTag> task, urd::builder<formalism::Program<LiftedTag>, formalism::Repository>& program);
template void translate_task_symbols(formalism::TaskView<GroundTag> task, urd::builder<formalism::Program<GroundTag>, formalism::Repository>& program);

}
