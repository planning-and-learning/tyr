// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_PROGRAM_BUILDER_HPP_
#define TYR_FORMALISM_DATALOG_PROGRAM_BUILDER_HPP_

#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/conjunctive_condition_builder.hpp"
#include "tyr/formalism/datalog/program_data.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_body_builder.hpp"
#include "tyr/formalism/datalog/rule_builder.hpp"
#include "tyr/formalism/function_builder.hpp"
#include "tyr/formalism/function_term_value_builder.hpp"
#include "tyr/formalism/object_builder.hpp"
#include "tyr/formalism/predicate_builder.hpp"

#include <optional>
#include <urd/elements/children.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>

namespace urd
{

/// The builder of Program: its record's members, each the counterpart of its record's.
template<::tyr::TaskKind T, typename C>
struct builder<::tyr::formalism::Program<T>, C>
{
    urd::key<::tyr::formalism::Program<T>> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Predicate<::tyr::formalism::StaticTag>, C>>> static_predicates;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Predicate<::tyr::formalism::FluentTag>, C>>> fluent_predicates;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Predicate<::tyr::formalism::DerivedTag>, C>>> derived_predicates;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Function<::tyr::formalism::StaticTag>, C>>> static_functions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Function<::tyr::formalism::FluentTag>, C>>> fluent_functions;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Object, C>>> objects;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>>> static_atoms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> fluent_atoms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>, C>>> derived_atoms;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::StaticTag>, C>>> static_fterm_values;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::FunctionTermValue<::tyr::GroundTag, ::tyr::formalism::FluentTag>, C>>> fluent_fterm_values;
    std::optional<urd::child<::tyr::formalism::RuleBody<::tyr::GroundTag>, C>> goal;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Rule<T>, C>>> rules;

    using fields = urd::Fields<urd::field<"static_predicates", &builder::static_predicates>,
                               urd::field<"fluent_predicates", &builder::fluent_predicates>,
                               urd::field<"derived_predicates", &builder::derived_predicates>,
                               urd::field<"static_functions", &builder::static_functions>,
                               urd::field<"fluent_functions", &builder::fluent_functions>,
                               urd::field<"objects", &builder::objects>,
                               urd::field<"static_atoms", &builder::static_atoms>,
                               urd::field<"fluent_atoms", &builder::fluent_atoms>,
                               urd::field<"derived_atoms", &builder::derived_atoms>,
                               urd::field<"static_fterm_values", &builder::static_fterm_values>,
                               urd::field<"fluent_fterm_values", &builder::fluent_fterm_values>,
                               urd::field<"goal", &builder::goal>,
                               urd::field<"rules", &builder::rules>>;
};

}  // namespace urd

namespace tyr::formalism
{

/// Lists everything of the program but its rules in a program builder of a layer over the program's (its records, as
/// they are).
template<TaskKind T>
void list_except_rules(ProgramView<T> element, urd::builder<Program<T>, Repository>& result)
{
    urd::extend(result.static_predicates, element.template predicates<StaticTag>());
    urd::extend(result.fluent_predicates, element.template predicates<FluentTag>());
    urd::extend(result.derived_predicates, element.template predicates<DerivedTag>());
    urd::extend(result.static_functions, element.template functions<StaticTag>());
    urd::extend(result.fluent_functions, element.template functions<FluentTag>());
    urd::extend(result.objects, element.objects());
    urd::extend(result.static_atoms, element.template atoms<StaticTag>());
    urd::extend(result.fluent_atoms, element.template atoms<FluentTag>());
    urd::extend(result.derived_atoms, element.template atoms<DerivedTag>());
    urd::extend(result.static_fterm_values, element.template fterm_values<StaticTag>());
    urd::extend(result.fluent_fterm_values, element.template fterm_values<FluentTag>());

    if (const auto goal = element.goal())
        urd::assign(result.goal, *goal);
}

}

#endif
