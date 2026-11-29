// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_VARIABLE_DEPENDENCY_GRAPH_HPP_
#define TYR_FORMALISM_VARIABLE_DEPENDENCY_GRAPH_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/variable_dependency_graph_details.hpp"

#include <fmt/base.h>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::formalism
{

class VariableDependencyGraph
{
public:
    explicit VariableDependencyGraph(ConjunctiveConditionView<LiftedTag> condition);

    [[nodiscard]] const auto& unary() const noexcept { return m_unary_dependencies; }

    [[nodiscard]] const auto& binary() const noexcept { return m_binary_dependencies; }

    /**
     * Getters
     */

    [[nodiscard]] auto k() const noexcept { return m_k; }

private:
    ygg::uint_t m_k;

    details::UnaryDependencies m_unary_dependencies;
    details::BinaryDependencies m_binary_dependencies;
};
}

/// A condition's variable dependency graph: one DOT graph per kind of binary dependency.
template<>
struct fmt::formatter<tyr::formalism::VariableDependencyGraph> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::formalism::VariableDependencyGraph& value, fmt::format_context& context) const;
};

#endif
