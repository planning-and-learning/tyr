// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STATE_BUILDER_HPP_
#define TYR_PLANNING_STATES_STATE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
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
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/storages/atom_storage_builder.hpp"
#include "tyr/planning/states/storages/ground/fact_storage_builder.hpp"
#include "tyr/planning/states/storages/lifted/fact_storage_builder.hpp"
#include "tyr/planning/states/storages/numeric_storage_builder.hpp"
#include "tyr/planning/states/storages/state_storage.hpp"
#include "tyr/planning/states/timeline_builder.hpp"

#include <concepts>
#include <cstddef>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/handle.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/elements/view.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace urd
{

/// A state's builder: its record's members (state_data.hpp), each storage held in place as its builder (urd::built_form
/// of a storage's key: cleared in place with it, its buffers kept), of the state's context C (its state repository, or a
/// repository nesting it), through which they read the task's facts. A state builder is its storages, so it is always
/// unpacked. A repository's state builders are pooled (StateRepository::state_builder). A state being created has
/// no index until it is registered; a registered state's pooled builder (StateBuilderView) holds its index. It compares
/// by its contents (the fluent facts and numeric values), as the repository deduplicates states.
template<::tyr::TaskKind Kind, typename C>
struct builder<::tyr::planning::State<Kind>, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members, read and written by
    // name as the record's are.
    urd::key<::tyr::planning::State<Kind>> index;
    // Its parts, each a child: built while the state is (its repository checks their builders out with it:
    // StateRepository::state_builder), the key of a stored part where a lookup gave it back.
    urd::child<::tyr::planning::FactStorage<Kind>, C> fact_storage;
    urd::child<::tyr::planning::AtomStorage<Kind>, C> atom_storage;
    urd::child<::tyr::planning::NumericStorage<Kind>, C> numeric_storage;
    urd::child<::tyr::planning::Timeline, C> timeline;

    /// The state it is built from, registered or not, where it is a successor: the state repository's find and insert
    /// store it as its changes to it where the parent's storage is the repository's (its record's members do not hold
    /// it). None for a state built whole.
    std::optional<urd::shared_view<::tyr::planning::State<Kind>, C, builder>> parent;
    /// Its exact changes from its parent (apply_fired_effects).
    ::tyr::planning::StateDelta delta;

    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    void set(urd::index<::tyr::planning::State<Kind>> state) { index = state; }

    void set(urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>> fact) { urd::built(fact_storage).set(fact); }

    void set(urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>> variable, ::tyr::formalism::FDRValue value)
    { set(urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>(variable, value)); }

    void set(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>> fterm, ygg::float_t value)
    { urd::built(numeric_storage).set(fterm, value); }

    /// The value an effect gives `fterm`: a number, or none (it then depends on a duration not fixed yet: its temporal
    /// part's value).
    void set(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>> fterm, std::optional<ygg::float_t> value)
    {
        if (value.has_value())
            urd::built(numeric_storage).set(fterm, *value);
        else
            urd::built(numeric_storage).unset(fterm);
    }

    void set(urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>> atom) { urd::built(atom_storage).set(atom); }

    /// A fact's view (borrowed or computed): its fact set.
    template<urd::ViewOf<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>> V>
    void set(const V& fact)
    { set(fact.variable().index(), fact.value()); }

    void set(::tyr::formalism::FDRVariableView<::tyr::formalism::FluentTag> view, ::tyr::formalism::FDRValue value) { set(view.index(), value); }

    void set(::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::FluentTag> view, ygg::float_t value) { set(view.index(), value); }

    void set(::tyr::formalism::AtomView<::tyr::GroundTag, ::tyr::formalism::DerivedTag> view) { set(view.index()); }

    /// Empties it: its parts' builders emptied (their buffers kept), its index none.
    void clear()
    {
        index = {};
        clear_unextended_part();
        clear_extended_part();
        parent.reset();
        delta.clear();
    }

    void clear_unextended_part()
    {
        urd::clear_fields(urd::built(fact_storage));
        urd::clear_fields(urd::built(numeric_storage));
        urd::clear_fields(urd::built(timeline));
    }

    void clear_extended_part() { urd::clear_fields(urd::built(atom_storage)); }

    /// Takes a state's facts, numeric values and agenda (a view of it: registered, or another builder's).
    template<typename V>
    void assign_unextended_part(const V& state)
    {
        urd::build_from(state.fact_storage(), urd::built(fact_storage));
        urd::build_from(state.numeric_storage(), urd::built(numeric_storage));
        urd::build_from(state.timeline(), urd::built(timeline));
    }

    /// Takes a state's derived atoms (a view of it: registered, or another builder's).
    template<typename V>
    void assign_extended_part(const V& state)
    { urd::build_from(state.atom_storage(), urd::built(atom_storage)); }

    /// Takes a state whole: its storages and its index (none for a state being built).
    void assign(const ::tyr::planning::StateBuilderView<Kind>& state)
    {
        assign_unextended_part(state);
        assign_extended_part(state);
        index = state.pack().index();
        parent.reset();
        delta.clear();
    }

    void resize_fluent_facts(size_t size)
        requires std::same_as<Kind, ::tyr::GroundTag>
    { urd::built(fact_storage).resize(size); }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"fact_storage", &builder::fact_storage>,
                           urd::field<"atom_storage", &builder::atom_storage>,
                           urd::field<"numeric_storage", &builder::numeric_storage>,
                           urd::field<"timeline", &builder::timeline>> {};
    }

    /// A state is identified by its unextended content: its facts, numeric values and agenda, not its derived
    /// atoms (the axioms' closure of the others). urd::hash_content / urd::equal_content compare states by it whichever
    /// repository they are read through (a parallel search's workers').
    static constexpr auto identifying_members() noexcept { return urd::Members<&builder::fact_storage, &builder::numeric_storage, &builder::timeline> {}; }

    static constexpr auto functions() noexcept
    {
        using FluentTerm = ::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>;
        using DerivedAtom = ::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>;
        constexpr auto mutators = urd::Functions<
            urd::function<"set", static_cast<void (builder::*)(urd::index<::tyr::planning::State<Kind>>)>(&builder::set), urd::arg<"state">>,
            urd::function<"set",
                          static_cast<void (builder::*)(urd::data<::tyr::formalism::FDRFact<::tyr::formalism::FluentTag>>)>(&builder::set),
                          urd::arg<"fact">>,
            urd::function<"set", static_cast<void (builder::*)(urd::index<FluentTerm>, ygg::float_t)>(&builder::set), urd::arg<"fterm">, urd::arg<"value">>,
            urd::function<"set", static_cast<void (builder::*)(urd::index<DerivedAtom>)>(&builder::set), urd::arg<"atom">>,
            urd::function<"set",
                          static_cast<void (builder::*)(::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::FluentTag>, ygg::float_t)>(
                              &builder::set),
                          urd::arg<"fterm">,
                          urd::arg<"value">>,
            urd::function<"set",
                          static_cast<void (builder::*)(::tyr::formalism::AtomView<::tyr::GroundTag, ::tyr::formalism::DerivedTag>)>(&builder::set),
                          urd::arg<"atom">>,
            urd::function<"clear", &builder::clear>,
            urd::function<"clear_unextended_part", &builder::clear_unextended_part>,
            urd::function<"clear_extended_part", &builder::clear_extended_part>,
            urd::function<"assign_unextended_part", &builder::template assign_unextended_part<::tyr::planning::StateBuilderView<Kind>>, urd::arg<"state">>,
            urd::function<"assign_extended_part", &builder::template assign_extended_part<::tyr::planning::StateBuilderView<Kind>>, urd::arg<"state">>,
            urd::function<"assign", &builder::assign, urd::arg<"state">>> {};
        // resize_fluent_facts, where it has it (a ground state: a value per FDR variable).
        if constexpr (std::same_as<Kind, ::tyr::GroundTag>)
            return mutators + urd::Functions<urd::function<"resize_fluent_facts", &builder::resize_fluent_facts, urd::arg<"size">>> {};
        else
            return mutators;
    }
};

}  // namespace urd

#endif
