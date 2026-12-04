// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/state_routing/dist_hash.hpp"

#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/planning/heuristics/lmcut.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <stdexcept>
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::planning
{

template<TaskKind Kind>
void DistHash<Kind, LMCutDistHashTag>::initialize(const StateBuilderView<Kind>& start_state)
{
    if (m_initialized)
        throw std::logic_error("LMCutDistHash::initialize(...): distribution features are already initialized.");

    const auto& task = start_state.context().task();
    auto heuristic = LMCutHeuristic<Kind>(task, ygg::ExecutionContext::create(1), CostMode::UNIT);
    auto atoms = heuristic.compute_cut_frontier_atoms(start_state);

    for (const auto fact : task->task().goal().template facts<formalism::PositiveTag>())
        if (const auto atom = fact.atom())
            atoms.push_back(*atom);

    std::ranges::sort(atoms, {}, [](const auto atom) { return atom.index(); });
    atoms.erase(std::ranges::unique(atoms, {}, [](const auto atom) { return atom.index(); }).begin(), atoms.end());

    m_features.reserve(atoms.size());
    for (const auto atom : atoms)
    {
        const auto fact = task->fdr_context()->fact(atom);
        m_features.push_back(Feature { atom.index(), urd::data<formalism::FDRFact<formalism::FluentTag>>(fact.variable().index(), fact.value()) });
    }

    m_initialized = true;
}

template<TaskKind Kind>
template<StateReadable V>
ygg::hash_t DistHash<Kind, LMCutDistHashTag>::hash(const V& state) const noexcept
{
    assert(m_initialized);
    if (m_features.empty())
        // No selected propositional features means LM-cut provides no partitioning signal.
        return m_fallback.hash(state);

    auto result = static_cast<ygg::hash_t>(m_seed);
    for (const auto& feature : m_features)
        if (state.fact_storage().get(feature.fact.variable) == feature.fact.value)
            urd::hash_combine(result, feature.atom);
    return result;
}

template class DistHash<GroundTag, LMCutDistHashTag>;
template class DistHash<LiftedTag, LMCutDistHashTag>;
template ygg::hash_t DistHash<GroundTag, LMCutDistHashTag>::hash(const StateBuilderView<GroundTag>&) const noexcept;
template ygg::hash_t DistHash<LiftedTag, LMCutDistHashTag>::hash(const StateBuilderView<LiftedTag>&) const noexcept;

}
