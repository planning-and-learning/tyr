// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/successors/successors.hpp"

#include "../../../metric.hpp"
#include "../../successors/check_repository.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/ground/successor_generator.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_label.hpp"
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

namespace
{
/// The parent the environment set in the successor (logic_error where it was not written).
template<TaskKind Kind>
const SharedStateBuilderView<Kind>& parent_of(const DeterministicSuccessorBuilder<Kind>& successor)
{
    if (!successor.parent.has_value())
        throw std::logic_error("successors: the successor has no parent: the environment writes it (for_each_successor, successor).");
    return *successor.parent;
}

/// `successor`, unless making a node consumed it already.
template<TaskKind Kind>
DeterministicSuccessorBuilder<Kind>& unconsumed(DeterministicSuccessorBuilder<Kind>& successor)
{
    if (successor.state == nullptr)
        throw std::invalid_argument("successors: the successor was consumed: intern or node made its node.");
    return successor;
}

/// `successor`, closed under the axioms (logic_error otherwise: AxiomEvaluator::extend, or found registered).
template<TaskKind Kind>
DeterministicSuccessorBuilder<Kind>& closed(DeterministicSuccessorBuilder<Kind>& successor, std::string_view step)
{
    auto& written = unconsumed(successor);
    if (!written.closed)
        throw std::logic_error(fmt::format("{}: the successor is not closed under the axioms (AxiomEvaluator::extend).", step));
    return written;
}
}

template<TaskKind Kind>
const StateRepository<Kind>& DeterministicSuccessorBuilder<Kind>::repository() const
{ return parent_of(*this).context(); }

template<TaskKind Kind>
LabeledNodeBuilder<Kind> StateRepository<Kind>::intern(SuccessorBuilder<DeterministicTag, Kind>& successor)
{
    auto& written = closed(successor, "StateRepository::intern");
    auto& state = *written.state;
    const auto metric = evaluate_successor_metric(*this, state, written.auxiliary_value);
    if (state.index.is_none())
        ::tyr::planning::intern(*this, state, parent_of(written), written.delta);
    auto labeled = LabeledNodeBuilder<Kind> {};
    if (std::holds_alternative<urd::index<Transition>>(written.label))
        urd::store(labeled.label, std::get<urd::index<Transition>>(written.label));
    else
        urd::store(labeled.label, intern(std::get<TransitionLabel<Kind>>(written.label)));
    urd::builder_of(labeled.node, builders()) = NodeBuilder<Kind> { .index = {}, .state = std::move(written.state), .metric = metric };
    return labeled;
}

namespace
{
/// The label of a successor kept without interning: its transition as a builder of the labeled node's own, a borrowed
/// binding copied (a ground binding is its ground action's row, interned already); a stored transition by its key.
template<TaskKind Kind>
void keep_label(const DeterministicSuccessorBuilder<Kind>& successor, LabeledNodeBuilder<Kind>& labeled, const StateRepository<Kind>& repository)
{
    if (std::holds_alternative<urd::index<Transition>>(successor.label))
    {
        urd::store(labeled.label, std::get<urd::index<Transition>>(successor.label));
        return;
    }
    const auto& transition = std::get<TransitionLabel<Kind>>(successor.label);
    auto& label = urd::builder_of(labeled.label, repository.builders());
    label.kind = transition.kind;
    label.open = transition.open;
    label.binding.reset();
    if (!transition.binding.has_value())
        return;
    const auto& binding = *transition.binding;
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        urd::store(label.binding.emplace(), binding.index());
    }
    else
    {
        auto& row = urd::builder_of(label.binding.emplace(), repository.builders());
        urd::store(row.relation, action_of(binding));
        row.values.clear();
        for (const auto value : binding.values())
            row.values.push_back(value);
    }
}
}

template<TaskKind Kind>
LabeledNodeBuilder<Kind> DeterministicSuccessorBuilder<Kind>::labeled_node()
{
    auto& written = unconsumed(*this);
    const auto& repository = written.repository();
    const auto metric = evaluate_successor_metric(repository, *written.state, written.auxiliary_value);
    auto labeled = LabeledNodeBuilder<Kind> {};
    keep_label(written, labeled, repository);
    urd::builder_of(labeled.node, repository.builders()) = NodeBuilder<Kind> { .index = {}, .state = std::move(written.state), .metric = metric };
    return labeled;
}

template<TaskKind Kind>
std::vector<OwnedLabeledNodeBuilderView<Kind>> Environment<DeterministicTag, Kind>::successors(const NodeBuilderView<Kind>& node, bool intern)
{
    auto& generator = *m_successor_generator;
    auto& repository = *m_state_repository;
    auto& axiom_evaluator = *m_axiom_evaluator;
    auto result = std::vector<OwnedLabeledNodeBuilderView<Kind>> {};
    for_each_successor(node,
                       [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                       {
                           if (intern)
                               repository.find(successor);
                           axiom_evaluator.extend(successor);
                           if (!generator.applicable(successor))
                               return;
                           if (intern)
                               result.emplace_back(repository.intern(successor), &repository);
                           else
                               result.emplace_back(successor.labeled_node(), &repository);
                       });
    return result;
}

template std::vector<OwnedLabeledNodeBuilderView<GroundTag>> Environment<DeterministicTag, GroundTag>::successors(const NodeBuilderView<GroundTag>&, bool);
template std::vector<OwnedLabeledNodeBuilderView<LiftedTag>> Environment<DeterministicTag, LiftedTag>::successors(const NodeBuilderView<LiftedTag>&, bool);
template struct DeterministicSuccessorBuilder<GroundTag>;
template struct DeterministicSuccessorBuilder<LiftedTag>;
template LabeledNodeBuilder<GroundTag> StateRepository<GroundTag>::intern(SuccessorBuilder<DeterministicTag, GroundTag>&);
template LabeledNodeBuilder<LiftedTag> StateRepository<LiftedTag>::intern(SuccessorBuilder<DeterministicTag, LiftedTag>&);

}
