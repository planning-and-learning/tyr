// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_CONJUNCTIVE_EFFECT_DATA_HPP_
#define TYR_FORMALISM_PLANNING_CONJUNCTIVE_EFFECT_DATA_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/numeric_effect_data.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"

#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/tags.hpp>
#include <utility>

namespace urd
{

template<>
struct data<::tyr::formalism::ConjunctiveEffect<::tyr::LiftedTag>>
{
    urd::key<::tyr::formalism::ConjunctiveEffect<::tyr::LiftedTag>> index;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::FluentTag>>>, urd::flat> literals;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::NumericEffect<::tyr::LiftedTag, ::tyr::formalism::FluentTag>>>, urd::flat> numeric_effects;
    urd::flat_optional<urd::index<::tyr::formalism::NumericEffect<::tyr::LiftedTag, ::tyr::formalism::TotalCostTag>>> total_cost_effect;  // :action-cost

    data() = default;

    data(urd::Store<urd::sequence<urd::index<::tyr::formalism::Literal<::tyr::LiftedTag, ::tyr::formalism::FluentTag>>>, urd::flat> literals_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::NumericEffect<::tyr::LiftedTag, ::tyr::formalism::FluentTag>>>, urd::flat> numeric_effects_,
         urd::flat_optional<urd::index<::tyr::formalism::NumericEffect<::tyr::LiftedTag, ::tyr::formalism::TotalCostTag>>> total_cost_effect_) :
        index(),
        literals(std::move(literals_)),
        numeric_effects(std::move(numeric_effects_)),
        total_cost_effect(std::move(total_cost_effect_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"literals", &data::literals, urd::sorted, urd::unique>,
                           urd::field<"numeric_effects", &data::numeric_effects, urd::sorted, urd::unique>,
                           urd::field<"total_cost_effect", &data::total_cost_effect>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::ConjunctiveEffect<::tyr::LiftedTag>> key() const noexcept
    { return urd::key<::tyr::formalism::ConjunctiveEffect<::tyr::LiftedTag>>(index); }
};

template<>
struct data<::tyr::formalism::ConjunctiveEffect<::tyr::GroundTag>>
{
    urd::key<::tyr::formalism::ConjunctiveEffect<::tyr::GroundTag>> index;
    urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> add_facts;
    urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> del_facts;
    urd::Store<urd::sequence<urd::index<::tyr::formalism::NumericEffect<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> numeric_effects;
    urd::flat_optional<urd::index<::tyr::formalism::NumericEffect<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>>> total_cost_effect;  // :action-cost

    data() = default;

    data(urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> add_facts_,
         urd::Store<urd::sequence<urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>>, urd::flat> del_facts_,
         urd::Store<urd::sequence<urd::index<::tyr::formalism::NumericEffect<::tyr::GroundTag, ::tyr::formalism::FluentTag>>>, urd::flat> numeric_effects_,
         urd::flat_optional<urd::index<::tyr::formalism::NumericEffect<::tyr::GroundTag, ::tyr::formalism::TotalCostTag>>> total_cost_effect_) :
        index(),
        add_facts(std::move(add_facts_)),
        del_facts(std::move(del_facts_)),
        numeric_effects(std::move(numeric_effects_)),
        total_cost_effect(std::move(total_cost_effect_))
    {
    }

    data(const data& other) = delete;
    data& operator=(const data& other) = delete;
    data(data&& other) = default;
    data& operator=(data&& other) = default;
    ~data() = default;

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"add_facts", &data::add_facts, urd::sorted, urd::unique>,
                           urd::field<"del_facts", &data::del_facts, urd::sorted, urd::unique>,
                           urd::field<"numeric_effects", &data::numeric_effects, urd::sorted, urd::unique>,
                           urd::field<"total_cost_effect", &data::total_cost_effect>> {};
    }

    static constexpr auto cista_members() noexcept { return urd::cista_members_of<data>(); }

    [[nodiscard]] urd::key<::tyr::formalism::ConjunctiveEffect<::tyr::GroundTag>> key() const noexcept
    { return urd::key<::tyr::formalism::ConjunctiveEffect<::tyr::GroundTag>>(index); }
};

}

namespace tyr::formalism
{
/// The member holding the P-facts of a ground conjunctive effect: add (positive) or delete (negative).
template<urd::HasFields R, PolarityKind P>
inline constexpr auto effect_facts_of =
    tagged_member_pointer<PositiveNegativeTags, P, &R::add_facts, &R::del_facts>;
}

#endif
