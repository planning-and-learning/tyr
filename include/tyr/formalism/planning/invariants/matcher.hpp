// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INVARIANTS_MATCHER_HPP_
#define TYR_FORMALISM_PLANNING_INVARIANTS_MATCHER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/unification/substitution.hpp"

#include <cassert>
#include <cstddef>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>

namespace tyr::formalism::invariant
{
/// A set of binding indices.
using BindingSet = urd::Store<urd::set<std::size_t>, urd::dense>;

struct InvariantMatchData
{
public:
    InvariantMatchData(InvariantView invariant, urd::Store<urd::sequence<unification::SubstitutionFunction<urd::index<Object>>>> rigid_variable_bindings);

    [[nodiscard]] auto invariant() const noexcept { return m_invariant; }

    [[nodiscard]] const auto& rigid_variable_bindings() const noexcept { return m_rigid_variable_bindings; }

    [[nodiscard]] const auto& postings() const noexcept { return m_postings; }

private:
    void build_postings();

private:
    InvariantView m_invariant;
    urd::Store<urd::sequence<unification::SubstitutionFunction<urd::index<Object>>>> m_rigid_variable_bindings;

    /// postings[p][o] holds b iff the b-th binding binds object o to rigid parameter p.
    urd::Store<urd::sequence<urd::Store<urd::map<urd::index<Object>, BindingSet>>>> m_postings;
};

using InvariantMatchDataList = urd::Store<urd::sequence<InvariantMatchData>>;

struct QueryResult
{
    struct Match
    {
        size_t invariant_index;
        size_t binding_index;
    };

    urd::Store<urd::sequence<Match>> matches;
};

struct QueryWorkspace
{
    BindingSet candidates;
    BindingSet matches;
};

class Matcher
{
public:
    Matcher(InvariantMatchDataList invariant_match_data);

    void query(AtomView<GroundTag, FluentTag> ground_atom, QueryResult& result, QueryWorkspace& workspace) const;

    [[nodiscard]] QueryResult query(AtomView<GroundTag, FluentTag> atom) const;

private:
    InvariantMatchDataList m_invariant_match_data;
};

}

#endif
