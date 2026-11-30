// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_UNIFICATION_SUBSTITUTION_HPP_
#define TYR_FORMALISM_UNIFICATION_SUBSTITUTION_HPP_

#include "tyr/formalism/parameter_position.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <fmt/base.h>
#include <optional>
#include <span>
#include <urd/elements/concepts.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/less.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/ordered_map.hpp>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/indexed.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::formalism::unification
{

template<typename T>
class SubstitutionFunction : public urd::compared_by_identity<SubstitutionFunction<T>>
{
public:
    using value_type = T;

    SubstitutionFunction() = default;

    explicit SubstitutionFunction(const urd::Store<urd::sequence<ParameterPosition>>& parameters)
    {
        m_bindings.reserve(parameters.size());
        for (const auto parameter : parameters)
        {
            [[maybe_unused]] const auto [it, inserted] = m_bindings.try_emplace(parameter);
            assert(inserted && "Duplicate parameter in SubstitutionFunction domain");
        }
    }

    static SubstitutionFunction from_range(ParameterPosition offset, size_t size)
    {
        auto parameters = urd::Store<urd::sequence<ParameterPosition>> {};
        parameters.reserve(size);

        for (size_t i = 0; i < size; ++i)
            parameters.emplace_back(offset.value + i);

        return SubstitutionFunction(parameters);
    }

    [[nodiscard]] size_t size() const noexcept { return m_bindings.size(); }

    /// The parameters of the domain, in the order they were given.
    [[nodiscard]] std::span<const ParameterPosition> parameters() const noexcept { return m_bindings.keys(); }

    [[nodiscard]] bool contains_parameter(ParameterPosition p) const noexcept { return m_bindings.contains(p); }

    [[nodiscard]] bool is_bound(ParameterPosition p) const noexcept
    {
        const auto* slot = try_get(p);
        return slot != nullptr && slot->has_value();
    }

    [[nodiscard]] bool is_unbound(ParameterPosition p) const noexcept
    {
        const auto* slot = try_get(p);
        return slot != nullptr && !slot->has_value();
    }

    [[nodiscard]] const std::optional<T>* try_get(ParameterPosition p) const noexcept
    {
        const auto it = m_bindings.find(p);
        if (it == m_bindings.end())
            return nullptr;

        return &m_bindings.values()[m_bindings.position(it)];
    }

    [[nodiscard]] std::optional<T>* try_get(ParameterPosition p) noexcept { return const_cast<std::optional<T>*>(std::as_const(*this).try_get(p)); }

    const std::optional<T>& operator[](ParameterPosition p) const { return m_bindings.at(p); }

    std::optional<T>& operator[](ParameterPosition p) { return m_bindings.at(p); }

    [[nodiscard]] bool assign(ParameterPosition p, const T& value)
    {
        auto& slot = m_bindings.at(p);
        if (slot.has_value())
            return false;
        slot = value;
        return true;
    }

    [[nodiscard]] bool assign_or_check(ParameterPosition p, const T& value)
    {
        auto& slot = m_bindings.at(p);
        if (!slot.has_value())
        {
            slot = value;
            return true;
        }
        return urd::EqualTo<T> {}(*slot, value);
    }

    /// Returns true iff no parameter in the domain currently has a bound value.
    [[nodiscard]] bool is_identity() const noexcept
    {
        return std::ranges::all_of(m_bindings.values(), [](const auto& slot) { return !slot.has_value(); });
    }

    template<typename F>
    void for_each_binding(F f) const
    {
        for (const auto [parameter, slot] : m_bindings)
        {
            if (slot.has_value())
                f(parameter, *slot);
        }
    }

    // NOLINTNEXTLINE(bugprone-exception-escape): at() throws only for a key the map lacks, and it is given the map's own keys
    void reset() noexcept
    {
        for (const auto parameter : m_bindings.keys())
            m_bindings.at(parameter).reset();
    }

    static constexpr auto identifying_members() noexcept { return urd::Members<&SubstitutionFunction::parameters, &SubstitutionFunction::slots> {}; }

private:
    [[nodiscard]] std::span<const std::optional<T>> slots() const noexcept { return m_bindings.values(); }

    /// Each parameter of the domain with its value, unbound where it has none, in the order the parameters were given.
    urd::Store<urd::map<ParameterPosition, std::optional<T>>, urd::insertion_ordered> m_bindings;
};

}

/// A substitution: each parameter of its domain with its value, `_` where it has none, in the order its parameters were
/// given.
template<typename T>
struct fmt::formatter<tyr::formalism::unification::SubstitutionFunction<T>, char> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::formalism::unification::SubstitutionFunction<T>& value, fmt::format_context& ctx) const;
};

#endif
