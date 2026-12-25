// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DATALOG_PROGRAM_VIEW_HPP_
#define TYR_FORMALISM_DATALOG_PROGRAM_VIEW_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/program_data.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"

#include <algorithm>
#include <cstddef>
#include <fmt/base.h>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace urd
{
template<::tyr::TaskKind T, typename V>
struct view_mixin<::tyr::formalism::Program<T>, V>
{
    auto static_predicates() const noexcept { return member<&record_of<V>::static_predicates>(*this); }

    auto fluent_predicates() const noexcept { return member<&record_of<V>::fluent_predicates>(*this); }

    auto derived_predicates() const noexcept { return member<&record_of<V>::derived_predicates>(*this); }

    auto static_functions() const noexcept { return member<&record_of<V>::static_functions>(*this); }

    auto fluent_functions() const noexcept { return member<&record_of<V>::fluent_functions>(*this); }

    auto objects() const noexcept { return member<&record_of<V>::objects>(*this); }

    auto static_atoms() const noexcept { return member<&record_of<V>::static_atoms>(*this); }

    auto fluent_atoms() const noexcept { return member<&record_of<V>::fluent_atoms>(*this); }

    auto derived_atoms() const noexcept { return member<&record_of<V>::derived_atoms>(*this); }

    auto static_fterm_values() const noexcept { return member<&record_of<V>::static_fterm_values>(*this); }

    auto fluent_fterm_values() const noexcept { return member<&record_of<V>::fluent_fterm_values>(*this); }

    auto goal() const noexcept { return member<&record_of<V>::goal>(*this); }

    auto rules() const noexcept { return member<&record_of<V>::rules>(*this); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind F>
    auto predicates(F /*kind*/) const noexcept
    { return member<::tyr::formalism::program_predicates_of<record_of<V>, F>>(*this); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind F>
    auto functions(F /*kind*/) const noexcept
    { return member<::tyr::formalism::program_functions_of<record_of<V>, F>>(*this); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind F>
    auto atoms(F /*kind*/) const noexcept
    { return member<::tyr::formalism::program_atoms_of<record_of<V>, F>>(*this); }

    // user: one getter templated on the tag over the fields it chooses (next to the record), besides the plain getters.
    template<::tyr::formalism::FactKind F>
    auto fterm_values(F /*kind*/) const noexcept
    { return member<::tyr::formalism::program_fterm_values_of<record_of<V>, F>>(*this); }
};
}  // namespace urd

namespace tyr::formalism
{
/// The size of a table indexed by the indices of a program's rules: they sit in the program's layers, where its
/// transforms left them, so they need not be dense.
template<typename Rules>
std::size_t rule_index_bound(const Rules& rules)
{
    auto bound = std::size_t { 0 };
    for (const auto rule : rules)
        bound = std::max(bound, static_cast<std::size_t>(rule.index().value) + 1);
    return bound;
}
}

/// A program: its predicates, functions and objects as comments, then its facts, function values and rules, one per line, and its goal as a query ?- body.
template<tyr::TaskKind T>
struct fmt::formatter<urd::index_view<tyr::formalism::Program<T>, tyr::formalism::Repository>> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const urd::index_view<tyr::formalism::Program<T>, tyr::formalism::Repository>& value,
                                         fmt::format_context& context) const;
};

#endif
