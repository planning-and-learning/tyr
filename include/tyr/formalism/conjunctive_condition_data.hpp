// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_CONJUNCTIVE_CONDITION_DATA_HPP_
#define TYR_FORMALISM_CONJUNCTIVE_CONDITION_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/binary_operator_data.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"

#include <boost/mp11/detail/mp_list.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <type_traits>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>>
{
    urd::key<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> index;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Variable>>, urd::flat> variables;
    urd::index<urd::List<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::StaticTag>>> static_literals;
    urd::index<urd::List<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::FluentTag>>> fluent_literals;
    urd::index<urd::List<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::DerivedTag>>> derived_literals;
    urd::index<urd::List<::tyr::formalism::BinaryOperator<::tyr::LiftedTag, ::tyr::formalism::BooleanOperatorKind>>>
        numeric_constraints;

    data() = default;

    data(urd::Store<urd::sequence<urd::index<::tyr::formalism::Variable>>, urd::flat> variables_,
         urd::index<urd::List<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::StaticTag>>> static_literals_,
         urd::index<urd::List<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::FluentTag>>> fluent_literals_,
         urd::index<urd::List<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::DerivedTag>>> derived_literals_,
         urd::index<urd::List<::tyr::formalism::BinaryOperator<::tyr::LiftedTag, ::tyr::formalism::BooleanOperatorKind>>>
             numeric_constraints_) :
        index(),
        variables(std::move(variables_)),
        static_literals(std::move(static_literals_)),
        fluent_literals(std::move(fluent_literals_)),
        derived_literals(std::move(derived_literals_)),
        numeric_constraints(std::move(numeric_constraints_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    using fields = urd::Fields<urd::field<"variables", &data::variables>,
                           urd::field<"static_literals", &data::static_literals>,
                           urd::field<"fluent_literals", &data::fluent_literals>,
                           urd::field<"derived_literals", &data::derived_literals>,
                           urd::field<"numeric_constraints", &data::numeric_constraints>>;

    [[nodiscard]] urd::key<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>> key() const noexcept
    { return urd::key<::tyr::formalism::ConjunctiveCondition<::tyr::LiftedTag>>(index); }
};

template<>
struct data<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>>
{
    urd::key<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> index;
    urd::index<urd::List<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::StaticTag>>> static_literals;
    urd::index<urd::List<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::DerivedTag>>> derived_literals;
    urd::index<urd::List<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>> positive_facts;
    urd::index<urd::List<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>> negative_facts;
    urd::index<urd::List<::tyr::formalism::BinaryOperator<::tyr::GroundTag, ::tyr::formalism::BooleanOperatorKind>>>
        numeric_constraints;

    data() = default;

    data(urd::index<urd::List<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::StaticTag>>> static_literals_,
         urd::index<urd::List<::tyr::formalism::Literal<::tyr::GroundTag, ::tyr::formalism::DerivedTag>>> derived_literals_,
         urd::index<urd::List<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>> positive_facts_,
         urd::index<urd::List<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>> negative_facts_,
         urd::index<urd::List<::tyr::formalism::BinaryOperator<::tyr::GroundTag, ::tyr::formalism::BooleanOperatorKind>>>
             numeric_constraints_) :
        index(),
        static_literals(std::move(static_literals_)),
        derived_literals(std::move(derived_literals_)),
        positive_facts(std::move(positive_facts_)),
        negative_facts(std::move(negative_facts_)),
        numeric_constraints(std::move(numeric_constraints_))
    {
    }

    static constexpr bool copyable() noexcept
    {
        static_assert(std::is_trivially_copyable_v<data>, "a copyable record is trivially copyable");
        return true;
    }

    using fields = urd::Fields<urd::field<"static_literals", &data::static_literals>,
                           urd::field<"derived_literals", &data::derived_literals>,
                           urd::field<"positive_facts", &data::positive_facts>,
                           urd::field<"negative_facts", &data::negative_facts>,
                           urd::field<"numeric_constraints", &data::numeric_constraints>>;

    using identifying_members = urd::Members<&data::positive_facts, &data::negative_facts, &data::static_literals, &data::derived_literals, &data::numeric_constraints>;

    [[nodiscard]] urd::key<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>> key() const noexcept
    { return urd::key<::tyr::formalism::ConjunctiveCondition<::tyr::GroundTag>>(index); }
};

}

namespace tyr::formalism
{
/// The member holding the F-literals of a conjunctive condition: a ground one (planning's) holds its fluent part as FDR
/// facts.
template<urd::HasFields R, FactKind F, TaskKind T>
inline constexpr auto condition_literals_of = tagged_member_pointer<StaticFluentDerivedTags, F, &R::static_literals, &R::fluent_literals, &R::derived_literals>;
template<urd::HasFields R, FactKind F>
inline constexpr auto condition_literals_of<R, F, GroundTag> =
    tagged_member_pointer<boost::mp11::mp_list<StaticTag, DerivedTag>, F, &R::static_literals, &R::derived_literals>;

/// The member holding the P-facts of a ground conjunctive condition.
template<urd::HasFields R, PolarityKind P>
inline constexpr auto condition_facts_of = tagged_member_pointer<PositiveNegativeTags, P, &R::positive_facts, &R::negative_facts>;
}

#endif
