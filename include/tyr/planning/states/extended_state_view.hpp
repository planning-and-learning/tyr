// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_EXTENDED_STATE_VIEW_HPP_
#define TYR_PLANNING_STATES_EXTENDED_STATE_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/extended_state_builder.hpp"
#include "tyr/planning/states/storages/atom_storage_view.hpp"
#include "tyr/planning/states/unextended_state_view.hpp"

#include <fmt/base.h>
#include <urd/elements/children.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/formatter.hpp>

/// An extended state: what a state reads (StateReads), and its derived atoms.
template<::tyr::TaskKind Kind, typename V>
struct urd::view_mixin<::tyr::planning::ExtendedStateBuilder<Kind>, V> : ::tyr::planning::StateReads<Kind, V>
{
private:
    using Reads = ::tyr::planning::StateReads<Kind, V>;
    using DerivedAtom = ::tyr::formalism::Atom<::tyr::GroundTag, ::tyr::formalism::DerivedTag>;
    using DerivedAtomView = ::tyr::formalism::AtomView<::tyr::GroundTag, ::tyr::formalism::DerivedTag>;

    [[nodiscard]] const V& self() const noexcept { return static_cast<const V&>(*this); }

public:
    using Reads::atom_indices;
    using Reads::test;

    /// The state it extends.
    [[nodiscard]] const ::tyr::planning::SharedUnextendedStateBuilderView<Kind>& unextended() const noexcept { return *urd::record(self()).unextended; }

    [[nodiscard]] auto fact_storage() const { return unextended().fact_storage(); }

    [[nodiscard]] auto atom_storage() const { return urd::built_view(member<&record_of<V>::atom_storage>(*this)); }

    [[nodiscard]] auto numeric_storage() const { return unextended().numeric_storage(); }

    [[nodiscard]] auto timeline() const { return unextended().timeline(); }

    [[nodiscard]] bool test(urd::index<DerivedAtom> index) const { return atom_storage().test(index); }

    [[nodiscard]] bool test(DerivedAtomView view) const { return test(view.index()); }

    [[nodiscard]] auto atom_indices(::tyr::formalism::DerivedTag /*kind*/) const noexcept { return atom_storage().atoms(); }

    [[nodiscard]] auto derived_atoms() const noexcept { return this->atoms(::tyr::formalism::DerivedTag {}); }

    static constexpr auto functions() noexcept
    {
        return Reads::functions()
               + urd::Functions<urd::function<"unextended", &view_mixin::unextended>,
                                urd::function<"test", static_cast<bool (view_mixin::*)(urd::index<DerivedAtom>) const>(&view_mixin::test), urd::arg<"index">>,
                                urd::function<"test", static_cast<bool (view_mixin::*)(DerivedAtomView) const>(&view_mixin::test), urd::arg<"view">>,
                                urd::function<"derived_atoms", &view_mixin::derived_atoms>,
                                urd::function<"atoms", &view_mixin::template atoms_by_predicate<::tyr::formalism::DerivedTag>, urd::arg<"predicate">>> {};
    }
};

/// An extended state: its atoms, derived ones included, facts and numeric values.
template<::tyr::TaskKind Kind>
struct fmt::formatter<::tyr::planning::ExtendedStateBuilderView<Kind>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const ::tyr::planning::ExtendedStateBuilderView<Kind>& value, fmt::format_context& ctx) const;
};

#endif
