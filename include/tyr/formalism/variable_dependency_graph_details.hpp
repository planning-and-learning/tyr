// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_VARIABLE_DEPENDENCY_GRAPH_DETAILS_HPP_
#define TYR_FORMALISM_VARIABLE_DEPENDENCY_GRAPH_DETAILS_HPP_

#include "tyr/formalism/declarations.hpp"

#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/detail/mp_list.hpp>
#include <cassert>
#include <type_traits>
#include <urd/graph_types.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/graphs/bit_matrix.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::formalism::details
{

/// The literal dependency set of dep (unary or binary) for fact kind F and polarity P.
template<FactKind F, PolarityKind P, typename Dep>
auto& select_literal_dependency(Dep& dep) noexcept
{
    using D = std::remove_const_t<Dep>;
    using namespace boost::mp11;
    return tagged_member<mp_product<mp_list, StaticFluentDerivedTags, PositiveNegativeTags>,
                         mp_list<F, P>,
                         &D::static_positive_literal,
                         &D::static_negative_literal,
                         &D::fluent_positive_literal,
                         &D::fluent_negative_literal,
                         &D::derived_positive_literal,
                         &D::derived_negative_literal>(dep);
}

struct UnaryDependencies
{
    explicit UnaryDependencies(ygg::uint_t k_) : k(k_) {}

    /**
     * get_
     */

    template<FactKind F, PolarityKind P>
    [[nodiscard]] const auto& literal_dependency() const noexcept
    { return details::select_literal_dependency<F, P>(*this); }

    [[nodiscard]] const auto& numeric_dependency() const noexcept { return numeric_constraint; }

    /**
     * has_
     */

    template<FactKind F, PolarityKind P>
    [[nodiscard]] bool has_literal_dependency(ygg::uint_t p) const noexcept
    {
        assert(p < k);
        return literal_dependency<F, P>().contains(ParameterPosition { p });
    }

    [[nodiscard]] bool has_numeric_dependency(ygg::uint_t p) const noexcept
    {
        assert(p < k);
        return numeric_constraint.contains(ParameterPosition { p });
    }

    /// Whether a fluent or derived literal or a numeric constraint depends on it: whether it is checked against the state.
    [[nodiscard]] bool has_mutable_dependency(ygg::uint_t p) const noexcept
    {
        return has_literal_dependency<FluentTag, PositiveTag>(p) || has_literal_dependency<FluentTag, NegativeTag>(p)
               || has_literal_dependency<DerivedTag, PositiveTag>(p) || has_literal_dependency<DerivedTag, NegativeTag>(p) || has_numeric_dependency(p);
    }

    [[nodiscard]] bool has_dependency(ygg::uint_t p) const noexcept
    { return has_literal_dependency<StaticTag, PositiveTag>(p) || has_literal_dependency<StaticTag, NegativeTag>(p) || has_mutable_dependency(p); }

    ygg::uint_t k;

    urd::Set<ParameterPosition, urd::dense> static_positive_literal;
    urd::Set<ParameterPosition, urd::dense> static_negative_literal;
    urd::Set<ParameterPosition, urd::dense> fluent_positive_literal;
    urd::Set<ParameterPosition, urd::dense> fluent_negative_literal;
    urd::Set<ParameterPosition, urd::dense> derived_positive_literal;
    urd::Set<ParameterPosition, urd::dense> derived_negative_literal;
    urd::Set<ParameterPosition, urd::dense> numeric_constraint;
};

struct BinaryDependencies
{
    /// The k parameters of a condition, adjacent where they occur together in a literal (or constraint) of one kind.
    using Pairs = urd::Graph<ParameterPosition, urd::monotone, urd::undirected, urd::constant_adjacency>;

    /// Every member starts as the k parameters without edges: the first is built so, the others are copies of it.
    explicit BinaryDependencies(ygg::uint_t k_) :
        k(k_),
        static_positive_literal(urd::graph_data<std::pair<ParameterPosition, ParameterPosition>> { k_, {}, {} }),
        static_negative_literal(static_positive_literal),
        fluent_positive_literal(static_positive_literal),
        fluent_negative_literal(static_positive_literal),
        derived_positive_literal(static_positive_literal),
        derived_negative_literal(static_positive_literal),
        numeric_constraint(static_positive_literal)
    {
    }

    /**
     * get_
     */

    template<FactKind F, PolarityKind P>
    [[nodiscard]] const auto& literal_dependency() const noexcept
    { return details::select_literal_dependency<F, P>(*this); }

    [[nodiscard]] const auto& numeric_dependency() const noexcept { return numeric_constraint; }

    /**
     * has_
     */

    template<FactKind F, PolarityKind P>
    [[nodiscard]] bool has_literal_dependency(ygg::uint_t pi, ygg::uint_t pj) const
    { return literal_dependency<F, P>().adjacent(ParameterPosition { pi }, ParameterPosition { pj }); }

    [[nodiscard]] bool has_numeric_dependency(ygg::uint_t pi, ygg::uint_t pj) const
    { return numeric_constraint.adjacent(ParameterPosition { pi }, ParameterPosition { pj }); }

    /// Whether a fluent or derived literal or a numeric constraint depends on it: whether it is checked against the state.
    [[nodiscard]] bool has_mutable_dependency(ygg::uint_t pi, ygg::uint_t pj) const
    {
        return has_literal_dependency<FluentTag, PositiveTag>(pi, pj) || has_literal_dependency<FluentTag, NegativeTag>(pi, pj)
               || has_literal_dependency<DerivedTag, PositiveTag>(pi, pj) || has_literal_dependency<DerivedTag, NegativeTag>(pi, pj)
               || has_numeric_dependency(pi, pj);
    }

    [[nodiscard]] bool has_dependency(ygg::uint_t pi, ygg::uint_t pj) const
    {
        return has_literal_dependency<StaticTag, PositiveTag>(pi, pj) || has_literal_dependency<StaticTag, NegativeTag>(pi, pj)
               || has_mutable_dependency(pi, pj);
    }

    ygg::uint_t k;

    Pairs static_positive_literal;
    Pairs static_negative_literal;
    Pairs fluent_positive_literal;
    Pairs fluent_negative_literal;
    Pairs derived_positive_literal;
    Pairs derived_negative_literal;
    Pairs numeric_constraint;
};
}

#endif
