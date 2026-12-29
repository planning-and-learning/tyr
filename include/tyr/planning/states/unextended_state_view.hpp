// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_UNEXTENDED_STATE_VIEW_HPP_
#define TYR_PLANNING_STATES_UNEXTENDED_STATE_VIEW_HPP_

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
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"
#include "tyr/planning/states/storages/fact_storage_view.hpp"
#include "tyr/planning/states/storages/numeric_storage_view.hpp"
#include "tyr/planning/states/timeline_view.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <concepts>
#include <fmt/base.h>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <urd/elements/child.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/elements/view.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/row_view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

/// A state's builder, registered (SharedUnextendedStateBuilderView: shared from its repository's pool, its index set) or being built
/// (UnextendedStateBuilderView: borrowed, no index): its storages, each a view through the formalism repository, what it reads from
/// them through its task, and its index and packed form. Its context, the state repository of its task, must outlive the
/// view and its ranges.

namespace tyr::planning
{
/// What a view V reads of a state's facts and numeric values, through its storages (V's fact_storage() and
/// numeric_storage()) and its task: the same for a state and for an extended one.
template<TaskKind Kind, typename V>
struct StateReads
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] bool test(urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>> index) const
    { return self().context().task()->static_state().test(index); }

    [[nodiscard]] ygg::float_t value(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::StaticTag>> index) const
    { return self().context().task()->static_state().get(index); }

    [[nodiscard]] ::tyr::formalism::FDRValue value(urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>> index) const
    { return self().fact_storage().get(index); }

    [[nodiscard]] ygg::float_t value(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>> index) const
    { return self().numeric_storage().get(index); }

    [[nodiscard]] bool test(::tyr::formalism::AtomView<::tyr::GroundTag, ::tyr::formalism::StaticTag> view) const { return test(view.index()); }

    [[nodiscard]] bool test(::tyr::formalism::AtomView<::tyr::GroundTag, ::tyr::formalism::FluentTag> view) const
    {
        const auto fact = std::as_const(*self().context().task()->fdr_context()).fact(view);
        return fact && value(fact->variable()) == fact->value();
    }

    [[nodiscard]] ygg::float_t value(::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::StaticTag> view) const
    { return value(view.index()); }

    [[nodiscard]] ::tyr::formalism::FDRValue value(::tyr::formalism::FDRVariableView<::tyr::formalism::FluentTag> view) const { return value(view.index()); }

    [[nodiscard]] ygg::float_t value(::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::FluentTag> view) const
    { return value(view.index()); }

    /// Its fluent facts, as its fact storage holds them.
    [[nodiscard]] auto fluent_fact_index_values() const noexcept { return self().fact_storage().facts(); }

    /// The indices of its atoms of kind F: static ones its task's, fluent ones those of its facts.
    template<::tyr::formalism::FactKind F>
        requires(!std::same_as<F, ::tyr::formalism::DerivedTag>)
    [[nodiscard]] auto atom_indices(F /*kind*/) const noexcept
    {
        if constexpr (std::same_as<F, ::tyr::formalism::StaticTag>)
            return self().context().task()->static_state().atoms();
        else
            return self().fact_storage().atoms();
    }

    /// Its function term values of kind F: static ones its task's, fluent ones its numeric storage's.
    template<::tyr::formalism::FactKind F>
    [[nodiscard]] auto fterm_index_values(F /*kind*/) const noexcept
    {
        if constexpr (std::same_as<F, ::tyr::formalism::StaticTag>)
            return self().context().task()->static_state().fterm_index_values();
        else if constexpr (std::same_as<F, ::tyr::formalism::FluentTag>)
            return self().numeric_storage().fterm_values();
        else
            static_assert(false);
    }

    template<::tyr::formalism::FactKind F>
        requires requires(const V& view) { view.atom_indices(F {}); }
    [[nodiscard]] auto atoms(F /*kind*/) const noexcept
    {
        return self().atom_indices(F {})
               | std::views::transform([repository = self().context().task()->repository().get()](auto id) { return urd::resolve(id, *repository); });
    }

    template<::tyr::formalism::FactKind F>
        requires requires(const V& view) { view.atom_indices(F {}); }
    [[nodiscard]] auto atoms(::tyr::formalism::PredicateView<F> predicate) const
    { return atoms_by_predicate(predicate); }

    /// The facts, computed on the fly: each view owns its fact.
    [[nodiscard]] auto fluent_facts() const noexcept
    {
        return fluent_fact_index_values()
               | std::views::transform([repository = self().context().task()->repository().get()](auto fact)
                                       { return urd::resolve(std::move(fact), *repository); });
    }

    template<::tyr::formalism::FactKind F>
    [[nodiscard]] auto fterm_values(F /*kind*/) const noexcept
    {
        return fterm_index_values(F {})
               | std::views::transform([repository = self().context().task()->repository().get()](auto&& pair)
                                       { return std::make_pair(urd::resolve(pair.first, *repository), pair.second); });
    }

    [[nodiscard]] auto static_atoms() const noexcept { return atoms(::tyr::formalism::StaticTag {}); }

    [[nodiscard]] auto fluent_atoms() const noexcept { return atoms(::tyr::formalism::FluentTag {}); }

    [[nodiscard]] auto static_fterm_values() const noexcept { return fterm_values(::tyr::formalism::StaticTag {}); }

    [[nodiscard]] auto fluent_fterm_values() const noexcept { return fterm_values(::tyr::formalism::FluentTag {}); }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<
            urd::function<"test",
                          static_cast<bool (StateReads::*)(urd::index<::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::StaticTag>>) const>(
                              &StateReads::test),
                          urd::arg<"index">>,
            urd::function<"test",
                          static_cast<bool (StateReads::*)(::tyr::formalism::AtomView<::tyr::GroundTag, ::tyr::formalism::StaticTag>) const>(&StateReads::test),
                          urd::arg<"view">>,
            urd::function<"test",
                          static_cast<bool (StateReads::*)(::tyr::formalism::AtomView<::tyr::GroundTag, ::tyr::formalism::FluentTag>) const>(&StateReads::test),
                          urd::arg<"view">>,
            urd::function<"get",
                          static_cast<ygg::float_t (StateReads::*)(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::StaticTag>>)
                                          const>(&StateReads::value),
                          urd::arg<"index">>,
            urd::function<"get",
                          static_cast<::tyr::formalism::FDRValue (StateReads::*)(urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>>) const>(
                              &StateReads::value),
                          urd::arg<"index">>,
            urd::function<"get",
                          static_cast<ygg::float_t (StateReads::*)(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>>)
                                          const>(&StateReads::value),
                          urd::arg<"index">>,
            urd::function<"get",
                          static_cast<ygg::float_t (StateReads::*)(::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::StaticTag>) const>(
                              &StateReads::value),
                          urd::arg<"view">>,
            urd::function<"get",
                          static_cast<::tyr::formalism::FDRValue (StateReads::*)(::tyr::formalism::FDRVariableView<::tyr::formalism::FluentTag>) const>(
                              &StateReads::value),
                          urd::arg<"view">>,
            urd::function<"get",
                          static_cast<ygg::float_t (StateReads::*)(::tyr::formalism::FunctionTermView<::tyr::GroundTag, ::tyr::formalism::FluentTag>) const>(
                              &StateReads::value),
                          urd::arg<"view">>,
            urd::function<"fluent_fact_index_values", &StateReads::fluent_fact_index_values>,
            urd::function<"fluent_facts", &StateReads::fluent_facts>,
            urd::function<"static_atoms", &StateReads::static_atoms>,
            urd::function<"fluent_atoms", &StateReads::fluent_atoms>,
            urd::function<"static_fterm_values", &StateReads::static_fterm_values>,
            urd::function<"fluent_fterm_values", &StateReads::fluent_fterm_values>,
            urd::function<"atoms", &StateReads::template atoms_by_predicate<::tyr::formalism::StaticTag>, urd::arg<"predicate">>,
            urd::function<"atoms", &StateReads::template atoms_by_predicate<::tyr::formalism::FluentTag>, urd::arg<"predicate">>> {};
    }

protected:
    /// atoms(predicate), which is overloaded, under a name of its own for functions().
    template<::tyr::formalism::FactKind F>
    [[nodiscard]] auto atoms_by_predicate(::tyr::formalism::PredicateView<F> predicate) const
    {
        return atoms(F {}) | std::views::filter([predicate](auto atom) { return atom.predicate() == predicate; });
    }
};

}

/// A state being built, or a registered one unpacked: its parts as their builders' views (a state builder holds each part
/// built: StateRepository::state_builder), and what it reads through them.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::UnextendedStateBuilder<Kind>, V> : ::tyr::planning::StateReads<Kind, V>
{
private:
    using Reads = ::tyr::planning::StateReads<Kind, V>;

    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto fact_storage() const { return urd::built_view(member<&record_of<V>::fact_storage>(*this)); }

    [[nodiscard]] auto numeric_storage() const { return urd::built_view(member<&record_of<V>::numeric_storage>(*this)); }

    [[nodiscard]] auto timeline() const { return urd::built_view(member<&record_of<V>::timeline>(*this)); }

    /// Its packed form, the view of its builder's index, resolved through its repository (StateRepository::view): a
    /// registered state's; std::invalid_argument where it is not registered.
    [[nodiscard]] ::tyr::planning::UnextendedStateView<Kind> pack() const
        requires urd::Builder<urd::record_of<V>>
    {
        const ::tyr::planning::UnextendedStateView<Kind> packed = member<&record_of<V>::index>(*this);
        if (packed.index().is_none())
            throw std::invalid_argument("UnextendedState::pack: the state is not registered (it has no index).");
        return packed;
    }

    /// The state unpacked: its builder itself, shared without an owner (urd::unpacked: valid while the builder is;
    /// nothing is checked out).
    [[nodiscard]] ::tyr::planning::SharedUnextendedStateBuilderView<Kind> unpack() const
        requires urd::Builder<urd::record_of<V>>
    { return urd::unpacked(self()); }

    static constexpr auto functions() noexcept
    {
        // pack() and unpack(), where it has them (a builder's view).
        if constexpr (urd::Builder<urd::record_of<V>>)
            return urd::Functions<urd::function<"pack", &view_mixin::pack>, urd::function<"unpack", &view_mixin::unpack>> {} + Reads::functions();
        else
            return Reads::functions();
    }
};

/// A state, packed: registered (UnextendedStateView: the view of its record's index) or a record held outside its repository
/// (not registered): its storages packed, and the state unpacked (a registered one's with its index). A state as a
/// builder's child (what a node's state() gives: the view of the form the child holds) reads likewise, its unpack() that
/// of the form it holds.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::UnextendedState<Kind>, V>
{
private:
    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    [[nodiscard]] auto fact_storage() const noexcept { return member<&record_of<V>::fact_storage>(*this); }

    [[nodiscard]] auto numeric_storage() const noexcept { return member<&record_of<V>::numeric_storage>(*this); }

    [[nodiscard]] auto timeline() const noexcept { return member<&record_of<V>::timeline>(*this); }

    /// The state unpacked (urd::unpacked): a child by the form it holds; a registered state by its key (its index kept)
    /// and a record held outside its repository, each as its repository unpacks it.
    [[nodiscard]] ::tyr::planning::SharedUnextendedStateBuilderView<Kind> unpack() const { return urd::unpacked(self()); }

    /// The registered state it reads, by its index, in either form of a child: what identifies it, without unpacking
    /// it. std::invalid_argument where it is not registered.
    [[nodiscard]] ::tyr::planning::UnextendedStateView<Kind> pack() const
        requires requires(const V& view) { view.index(); }
    { return ::tyr::planning::UnextendedStateView<Kind>(self().index(), &self().context()); }

    static constexpr auto functions() noexcept
    {
        constexpr auto read = urd::Functions<urd::function<"unpack", &view_mixin::unpack>> {};
        if constexpr (requires(const V& view) { view.index(); })
            return urd::Functions<urd::function<"pack", &view_mixin::pack>> {} + read;
        else
            return read;
    }
};

namespace tyr::planning
{

/// A state read through its repository by its storages: a view of its builder or of its record.
template<typename V>
concept StateReadable = requires(const V& state) {
    state.fact_storage();
    state.numeric_storage();
    state.timeline();
};

}

/// A state, registered or being built: its atoms, facts and numeric values.
template<::tyr::TaskKind Kind>
struct fmt::formatter<::tyr::planning::SharedUnextendedStateBuilderView<Kind>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const ::tyr::planning::UnextendedStateBuilderView<Kind>& value, fmt::format_context& ctx) const;
};

template<::tyr::TaskKind Kind>
struct fmt::formatter<::tyr::planning::UnextendedStateBuilderView<Kind>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const ::tyr::planning::UnextendedStateBuilderView<Kind>& value, fmt::format_context& ctx) const;
};

#endif
