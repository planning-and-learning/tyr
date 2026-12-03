// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/successors/successors.hpp"

#include "tyr/planning/nodes/metric.hpp"
#include "../../successors/check_repository.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <concepts>
#include <fmt/format.h>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <urd/elements/view.hpp>
#include <utility>
#include <variant>
#include <vector>

namespace tyr::planning
{

template<TaskKind Kind>
LabeledNodeBuilder<Kind> StateRepository<Kind>::insert(SuccessorBuilder<DeterministicTag, Kind>& successor)
{
    auto& state = state_of(successor);
    if (state.index.is_none())
        this->insert(state);
    // Its label stored where it is built; its node, its metric the state's (closed under the axioms), taken.
    if (std::holds_alternative<urd::built_child<TransitionVariant, StateRepository<Kind>>>(successor.label))
        successor.label = this->insert(urd::built(successor.label), builders()).first.index();
    auto& node = urd::built(successor.node);
    node.metric = evaluate_successor_metric(*this, state, accumulators_of(successor));
    auto labeled = LabeledNodeBuilder<Kind> {};
    labeled.label = std::exchange(successor.label, {});
    labeled.node = std::exchange(successor.node, {});
    return labeled;
}

template<TaskKind Kind>
LabeledNodeBuilder<Kind> labeled_node(SuccessorBuilder<DeterministicTag, Kind>& successor, const StateRepository<Kind>& repository)
{
    auto& node = urd::built(successor.node);
    node.metric = evaluate_successor_metric(repository, state_of(successor), accumulators_of(successor));
    auto labeled = LabeledNodeBuilder<Kind> {};
    labeled.label = std::exchange(successor.label, {});
    labeled.node = std::exchange(successor.node, {});
    return labeled;
}

template<TaskKind Kind>
std::vector<OwnedLabeledNodeBuilderView<Kind>> Environment<DeterministicTag, Kind>::successors(const NodeBuilderView<Kind>& node, bool insert)
{
    auto& generator = *m_successor_generator;
    auto& repository = *m_state_repository;
    auto& axiom_evaluator = *m_axiom_evaluator;
    auto result = std::vector<OwnedLabeledNodeBuilderView<Kind>> {};
    for_each_successor(node,
                       [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                       {
                           if (insert)
                               repository.find(successor);
                           axiom_evaluator.extend(successor, repository);
                           if (!generator.applicable(successor, repository))
                               return;
                           if (insert)
                               result.emplace_back(repository.insert(successor), &repository);
                           else
                               result.emplace_back(labeled_node(successor, repository), &repository);
                       });
    return result;
}

template std::vector<OwnedLabeledNodeBuilderView<GroundTag>> Environment<DeterministicTag, GroundTag>::successors(const NodeBuilderView<GroundTag>&, bool);
template std::vector<OwnedLabeledNodeBuilderView<LiftedTag>> Environment<DeterministicTag, LiftedTag>::successors(const NodeBuilderView<LiftedTag>&, bool);
template LabeledNodeBuilder<GroundTag> labeled_node(SuccessorBuilder<DeterministicTag, GroundTag>&, const StateRepository<GroundTag>&);
template LabeledNodeBuilder<LiftedTag> labeled_node(SuccessorBuilder<DeterministicTag, LiftedTag>&, const StateRepository<LiftedTag>&);
template LabeledNodeBuilder<GroundTag> StateRepository<GroundTag>::insert(SuccessorBuilder<DeterministicTag, GroundTag>&);
template LabeledNodeBuilder<LiftedTag> StateRepository<LiftedTag>::insert(SuccessorBuilder<DeterministicTag, LiftedTag>&);

}
