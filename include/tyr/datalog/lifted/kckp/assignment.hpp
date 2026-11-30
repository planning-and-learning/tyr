// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_ASSIGNMENT_HPP_
#define TYR_DATALOG_ASSIGNMENT_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/parameter_position.hpp"

#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/index.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{

/**
 * EmptyAssignment
 */

struct EmptyAssignment
{
    static constexpr ygg::uint_t rank = 0;
};

/**
 * VertexAssignment
 */

struct VertexAssignment
{
    formalism::ParameterPosition index;
    urd::index<formalism::Object> object;

    VertexAssignment() : index(), object() {}

    VertexAssignment(formalism::ParameterPosition index_, urd::index<formalism::Object> object_) : index(index_), object(object_) {}

    /// Assigned: an object is set (a default assignment has none).
    [[nodiscard]] inline bool is_valid() const noexcept { return object != urd::index<formalism::Object>(); }

    static constexpr std::string_view name = "VertexAssignment";

    static constexpr auto fields() noexcept
    { return urd::Fields<urd::field<"index", &VertexAssignment::index>, urd::field<"object", &VertexAssignment::object>> {}; }
};

/**
 * EdgeAssignment
 */

/// @brief Encapsulate assignment of objects to variables of atoms.
struct EdgeAssignment
{
    formalism::ParameterPosition first_index;
    urd::index<formalism::Object> first_object;
    formalism::ParameterPosition second_index;
    urd::index<formalism::Object> second_object;

    EdgeAssignment() : first_index(), first_object(), second_index(), second_object() {}

    EdgeAssignment(formalism::ParameterPosition first_index_,
                   urd::index<formalism::Object> first_object_,
                   formalism::ParameterPosition second_index_,
                   urd::index<formalism::Object> second_object_) :
        first_index(first_index_),
        first_object(first_object_),
        second_index(second_index_),
        second_object(second_object_)
    {
    }

    [[nodiscard]] inline bool is_valid() const noexcept
    { return (first_index < second_index) && (first_object != urd::index<formalism::Object>()) && (second_object != urd::index<formalism::Object>()); }

    static constexpr std::string_view name = "EdgeAssignment";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"first_index", &EdgeAssignment::first_index>,
                           urd::field<"first_object", &EdgeAssignment::first_object>,
                           urd::field<"second_index", &EdgeAssignment::second_index>,
                           urd::field<"second_object", &EdgeAssignment::second_object>> {};
    }
};
}

#endif