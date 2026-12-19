// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_RULE_DATA_HPP_
#define TYR_FORMALISM_DATALOG_RULE_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <boost/mp11/detail/mp_list.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>

namespace urd
{
template<>
struct data<::tyr::formalism::Rule<::tyr::LiftedTag>>
{
    urd::key<::tyr::formalism::Rule<::tyr::LiftedTag>> index;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Variable>>, urd::flat> variables;
    urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> body;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::LiftedTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_heads;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::LiftedTag, ::tyr::formalism::DerivedTag>>>, urd::flat> derived_heads;
    urd::index<::tyr::formalism::RuleCost<::tyr::LiftedTag>> cost;  ///< The edge cost of deriving a head.

    data() = default;

    data(urd::Store<urd::sequence<urd::index<::tyr::formalism::Variable>>, urd::flat> variables_,
         urd::index<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> body_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::LiftedTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_heads_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::LiftedTag, ::tyr::formalism::DerivedTag>>>, urd::flat> derived_heads_,
         urd::index<::tyr::formalism::RuleCost<::tyr::LiftedTag>> cost_) :
        index(),
        variables(std::move(variables_)),
        body(body_),
        fluent_heads(std::move(fluent_heads_)),
        derived_heads(std::move(derived_heads_)),
        cost(cost_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variables", &data::variables>,
                           urd::field<"body", &data::body>,
                           urd::field<"fluent_heads", &data::fluent_heads, urd::sorted, urd::unique>,
                           urd::field<"derived_heads", &data::derived_heads, urd::sorted, urd::unique>,
                           urd::field<"cost", &data::cost>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Rule<::tyr::LiftedTag>> key() const noexcept { return urd::key<::tyr::formalism::Rule<::tyr::LiftedTag>>(index); }
};

template<>
struct data<::tyr::formalism::Rule<::tyr::GroundTag>>
{
    urd::key<::tyr::formalism::Rule<::tyr::GroundTag>> index;
    urd::index<::tyr::formalism::RuleBody<::tyr::GroundTag>> body;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_heads;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>>>, urd::flat> derived_heads;
    urd::index<::tyr::formalism::RuleCost<::tyr::GroundTag>> cost;  ///< The edge cost of deriving a head.

    data() = default;

    data(urd::index<::tyr::formalism::RuleBody<::tyr::GroundTag>> body_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> fluent_heads_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>>>, urd::flat> derived_heads_,
         urd::index<::tyr::formalism::RuleCost<::tyr::GroundTag>> cost_) :
        index(),
        body(body_),
        fluent_heads(std::move(fluent_heads_)),
        derived_heads(std::move(derived_heads_)),
        cost(cost_)
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"body", &data::body>,
                           urd::field<"fluent_heads", &data::fluent_heads, urd::sorted, urd::unique>,
                           urd::field<"derived_heads", &data::derived_heads, urd::sorted, urd::unique>,
                           urd::field<"cost", &data::cost>> {};
    }

    /// Identified by its content: identical ground rules are one rule.

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::Rule<::tyr::GroundTag>> key() const noexcept { return urd::key<::tyr::formalism::Rule<::tyr::GroundTag>>(index); }
};
}

namespace tyr::formalism
{
/// The member holding the F-heads of a rule: the atoms of the task's fluent predicates it derives, and of the derived
/// predicates (the task's, or the program's own).
template<urd::HasFields R, FactKind F>
inline constexpr auto heads_of = tagged_member_pointer<boost::mp11::mp_list<FluentTag, DerivedTag>, F, &R::fluent_heads, &R::derived_heads>;
}

#endif
