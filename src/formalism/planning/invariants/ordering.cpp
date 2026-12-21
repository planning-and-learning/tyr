// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/invariants/ordering.hpp"

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/repository.hpp"

#include <algorithm>
#include <cstddef>
#include <fmt/format.h>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <urd/elements/flat_containers.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <variant>
#include <vector>
#include <yggdrasil/formatting/cista_formatters.hpp>

namespace tyr::formalism::invariant
{
namespace
{
using Predicates = urd::Store<urd::set<PredicateView<FluentTag>>>;

/// The predicates of an invariant's residual, the atoms whose predicate is not taken yet.
struct Residual
{
    urd::Store<urd::sequence<PredicateView<FluentTag>>> predicates;
    std::size_t atoms = 0;
    bool informative = false;  ///< more than one atom, or one atom with a counted variable
};

Residual compute_residual(InvariantView invariant, const Predicates& taken)
{
    auto residual = Residual {};
    auto counted = false;
    const auto r = invariant.num_rigid_variables();
    for (const auto atom : invariant.atoms())
    {
        const auto predicate = atom.predicate();
        if (taken.contains(predicate))
            continue;
        ++residual.atoms;
        if (std::ranges::find(residual.predicates, predicate) == residual.predicates.end())
            residual.predicates.push_back(predicate);
        for (const auto term : atom.terms())
            std::visit(
                [&]<typename T>(const T& arg)
                {
                    if constexpr (std::is_same_v<T, ParameterPosition>)
                        counted = counted || arg.value >= r;
                },
                urd::detail::as_member<Term>(term));
    }
    residual.informative = residual.atoms > 1 || (residual.atoms == 1 && counted);
    return residual;
}

/// The residual predicates of candidate `i` that the residual of another candidate also contains.
std::size_t
count_stolen_predicates(std::size_t i, const urd::Store<urd::sequence<std::size_t>>& candidates, const urd::Store<urd::sequence<Residual>>& residuals)
{
    auto stolen = std::size_t { 0 };
    for (const auto predicate : residuals[i].predicates)
        for (const auto j : candidates)
            if (j != i && std::ranges::find(residuals[j].predicates, predicate) != residuals[j].predicates.end())
            {
                ++stolen;
                break;
            }
    return stolen;
}

template<typename Key>
urd::Store<urd::sequence<std::size_t>> keep_minimal(const urd::Store<urd::sequence<std::size_t>>& candidates, Key key)
{
    auto best = key(candidates.front());
    for (const auto i : candidates)
        best = std::min(best, key(i));
    auto kept = urd::Store<urd::sequence<std::size_t>> {};
    for (const auto i : candidates)
        if (key(i) == best)
            kept.push_back(i);
    return kept;
}
}

InvariantViewList compute_invariant_order_greedy(const InvariantViewList& invariants, const InvariantOrderOptions& options)
{
    auto unique = InvariantViewList {};
    for (const auto invariant : invariants)
        if (std::ranges::find(unique, invariant) == unique.end())
            unique.push_back(invariant);
    auto texts = urd::Store<urd::sequence<std::string>> {};
    for (const auto invariant : unique)
        texts.push_back(fmt::format("{}", invariant));

    auto rng = std::mt19937_64(options.random_seed);
    auto taken = Predicates {};
    auto used = urd::Store<urd::set<std::size_t>, urd::dense> {};
    auto residuals = urd::Store<urd::sequence<Residual>>(unique.size());
    auto order = InvariantViewList {};

    while (true)
    {
        auto candidates = urd::Store<urd::sequence<std::size_t>> {};
        auto rest = urd::Store<urd::sequence<std::size_t>> {};
        for (std::size_t i = 0; i < unique.size(); ++i)
        {
            if (used.contains(i))
                continue;
            residuals[i] = compute_residual(unique[i], taken);
            (residuals[i].informative ? candidates : rest).push_back(i);
        }
        // Informative invariants first; the others still follow, since their atoms that no earlier ground group
        // covered can form non-trivial mutex groups.
        if (candidates.empty())
            candidates = std::move(rest);
        if (candidates.empty())
            return order;

        for (const auto criterion : options.criteria)
        {
            switch (criterion)
            {
                case InvariantOrderCriterion::MinStolenPredicates:
                    candidates = keep_minimal(candidates, [&](std::size_t i) { return count_stolen_predicates(i, candidates, residuals); });
                    break;
                case InvariantOrderCriterion::MaxResidualAtoms:
                    candidates = keep_minimal(candidates, [&](std::size_t i) { return std::numeric_limits<std::size_t>::max() - residuals[i].atoms; });
                    break;
                case InvariantOrderCriterion::Lexicographic:
                    candidates = keep_minimal(candidates, [&](std::size_t i) { return texts[i]; });
                    break;
                case InvariantOrderCriterion::Random:
                    // mt19937_64's output is fixed by the standard, so the draw is the same on every platform.
                    candidates = { candidates[rng() % candidates.size()] };
                    break;
            }
        }

        const auto chosen = candidates.front();
        used.insert(chosen);
        order.push_back(unique[chosen]);
        for (const auto atom : unique[chosen].atoms())
            taken.insert(atom.predicate());
    }
}

// Views of different repository trees can compare equal, so the repository is compared by address; `synthesized` was
// interned below it and shares the indices of invariants interned there.
void validate_invariant_order(const InvariantViewList& invariant_order, const InvariantViewList& synthesized, const Repository& domain_repository)
{
    auto known = urd::Store<urd::set<urd::index<Invariant>>> {};
    for (const auto invariant : synthesized)
        known.insert(invariant.index());
    auto seen = urd::Store<urd::set<urd::index<Invariant>>> {};
    for (const auto invariant : invariant_order)
    {
        if (&invariant.context() != &domain_repository || !known.contains(invariant.index()))
            throw std::invalid_argument(fmt::format("Invariant order contains an invariant not synthesized for this domain:\n{}", invariant));
        if (!seen.insert(invariant.index()).second)
            throw std::invalid_argument(fmt::format("Invariant order contains an invariant twice:\n{}", invariant));
    }
}

}  // namespace tyr::formalism::invariant
