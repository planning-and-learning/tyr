// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_TASKS_LIFTED_CAUSAL_GRAPH_HPP_
#define TYR_SRC_PLANNING_TASKS_LIFTED_CAUSAL_GRAPH_HPP_

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <urd/elements/index.hpp>
#include <urd/repr/graphs/csr_graph.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <variant>

namespace tyr::planning
{

/// What a vertex of a causal graph stands for: a variable, a derived atom, a deterministic action or a conditional effect
/// of a ground task, by its key.
using CausalVertexLabel = std::variant<urd::index<formalism::FDRVariable<formalism::FluentTag>>,
                                       urd::index<formalism::Atom<GroundTag, formalism::DerivedTag>>,
                                       urd::index<formalism::Action<GroundTag, DeterministicTag>>,
                                       urd::index<formalism::ConditionalEffect<GroundTag>>>;
using CausalVertexIndex = urd::index<CausalVertexLabel>;

/// What the variables, derived atoms and actions of a ground task with only deterministic actions depend on: an edge
///  - from a variable to each action and conditional effect that changes it,
///  - from an action to the variables and derived atoms in its condition, and to its effects that count,
///  - from a conditional effect to those in its condition, and
///  - from a derived atom to those in the bodies of its axioms.
/// Actions and effects are vertices, so that the graph is linear in the size of the task.
using CausalGraph = urd::Store<urd::graph<CausalVertexIndex, std::monostate, CausalVertexLabel>, urd::frozen>;

struct TaskCausalGraph
{
    CausalGraph graph;
    /// What is needed in any case: the variables and derived atoms in the goal, and the actions with numeric effects.
    urd::Sequence<CausalVertexIndex> sources;
};

[[nodiscard]] TaskCausalGraph create_causal_graph(formalism::TaskView<GroundTag> task);

/// Whether an effect counts something: its value depends on how often it fires, not only on whether.
[[nodiscard]] bool counts(formalism::ConjunctiveEffectView<GroundTag> effect);

/// Calls visit(label) for each variable and derived atom in a condition.
void for_each_vertex_label(formalism::ConjunctiveConditionView<GroundTag> condition, const auto& visit)
{
    for (const auto fact : condition.positive_facts())
        visit(CausalVertexLabel(fact.variable().index()));
    for (const auto fact : condition.negative_facts())
        visit(CausalVertexLabel(fact.variable().index()));
    for (const auto literal : condition.derived_literals())
        visit(CausalVertexLabel(literal.atom().index()));
}

/// Calls visit(label) for each variable an effect changes.
void for_each_vertex_label(formalism::ConjunctiveEffectView<GroundTag> effect, const auto& visit)
{
    for (const auto fact : effect.add_facts())
        visit(CausalVertexLabel(fact.variable().index()));
    for (const auto fact : effect.del_facts())
        visit(CausalVertexLabel(fact.variable().index()));
}

}

#endif
