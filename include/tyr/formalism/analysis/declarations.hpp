/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_FORMALISM_ANALYSIS_DECLARATIONS_HPP_
#define TYR_FORMALISM_ANALYSIS_DECLARATIONS_HPP_

#include "tyr/formalism/analysis/variable_domain.hpp"
#include "tyr/formalism/declarations.hpp"

#include <fmt/ranges.h>
#include <string_view>
#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <vector>
#include <yggdrasil/core/family.hpp>

namespace tyr::formalism::analysis
{

/**
 * urd::index based internal representation of variable domains.
 */

template<typename Element, typename Payload>
struct Scoped
{
    urd::index<Element> element;
    Payload payload;

    static constexpr std::string_view name = "Scoped";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"element", &Scoped::element>, urd::field<"payload", &Scoped::payload>> {}; }
};

template<typename Element>
using SimpleScopedDomain = Scoped<Element, VariableDomainList>;

template<typename Element>
using SimpleScopedDomainMap = urd::Store<urd::map<urd::index<Element>, VariableDomainList>>;

template<typename Element>
using ScopedDomainMap = urd::Store<urd::map<urd::index<Element>, SimpleScopedDomain<Element>>>;

template<formalism::FactKind T>
using PredicateDomainMap = SimpleScopedDomainMap<formalism::Predicate<T>>;

template<formalism::FactKind T>
using FunctionDomainMap = SimpleScopedDomainMap<formalism::Function<T>>;

/**
 * View based external representation of variable domains.
 */

template<typename Element, typename Payload, typename C>
struct ScopedView
{
    urd::index_view<Element, C> element;
    Payload payload;

    static constexpr std::string_view name = "ScopedView";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"element", &ScopedView::element>, urd::field<"payload", &ScopedView::payload>> {}; }
};

template<typename C>
struct VariableDomainView
{
    urd::Store<urd::sequence<urd::index_view<formalism::Object, C>>> objects;

    auto begin() noexcept { return objects.begin(); }

    auto end() noexcept { return objects.end(); }

    [[nodiscard]] auto begin() const noexcept { return objects.begin(); }

    [[nodiscard]] auto end() const noexcept { return objects.end(); }

    [[nodiscard]] auto size() const noexcept { return objects.size(); }

    [[nodiscard]] bool empty() const noexcept { return objects.empty(); }

    auto& operator[](std::size_t i) noexcept { return objects[i]; }

    const auto& operator[](std::size_t i) const noexcept { return objects[i]; }

    static constexpr std::string_view name = "VariableDomainView";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"objects", &VariableDomainView::objects>> {}; }
};

template<typename C>
using VariableDomainViewList = urd::Store<urd::sequence<VariableDomainView<C>>>;

template<typename Element, typename C>
using SimpleScopedDomainView = ScopedView<Element, VariableDomainViewList<C>, C>;

template<typename Element, typename C>
using SimpleScopedDomainViewMap = urd::Store<urd::map<urd::index_view<Element, C>, VariableDomainViewList<C>>>;

template<typename Element, typename C>
using ScopedDomainViewMap = urd::Store<urd::map<urd::index_view<Element, C>, SimpleScopedDomainView<Element, C>>>;

template<formalism::FactKind T, typename C>
using PredicateDomainViewMap = SimpleScopedDomainViewMap<formalism::Predicate<T>, C>;

template<formalism::FactKind T, typename C>
using FunctionDomainViewMap = SimpleScopedDomainViewMap<formalism::Function<T>, C>;
}

/// A variable's domain is written as urd writes a record, not as fmt writes a range.
template<typename C, typename Char>
struct fmt::range_format_kind<tyr::formalism::analysis::VariableDomainView<C>, Char, void> : std::false_type
{
};

#endif
