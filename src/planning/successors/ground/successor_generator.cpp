// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/successor_generator.hpp"

#include "../outcome_distributions.hpp"
#include "../temporal_transitions.hpp"
#include "../transition_workspace.hpp"
#include "../transitions.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/action_effects.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/unextended_state_builder.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/firing.hpp"
#include "tyr/planning/successors/ground/match_tree/match_tree.hpp"
#include "tyr/planning/successors/successor_buffers.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{
using Source = NodeBuilderView<GroundTag>;
using Builder = UnextendedStateBuilder<GroundTag>;
using Bindings = urd::Sequence<formalism::ActionRowView>;
}

/// The applicable actions of a node's state (Impl::evaluate).
template<>
struct SuccessorGenerator<GroundTag>::Evaluation
{
    template<typename Definition>
    explicit Evaluation(const Definition& /*definition*/)
    {
    }
};

template<>
struct SuccessorGenerator<GroundTag>::Impl
{
    using ActionBindingMap = urd::Map<formalism::ActionRowView, formalism::ActionVariantView<GroundTag>>;
    using ActionMatchTrees = urd::Map<formalism::ActionVariantView<LiftedTag>, match_tree::MatchTreePtr<formalism::ActionVariant<GroundTag>>>;
    using MatchTree = match_tree::MatchTree<formalism::ActionVariant<GroundTag>>;

    struct Definition
    {
        explicit Definition(TaskPtr<GroundTag> task);

        TaskPtr<GroundTag> task;
        match_tree::MatchTreePtr<formalism::ActionVariant<GroundTag>> action_match_tree_prototype;
        ActionMatchTrees schema_match_tree_prototypes;
        ActionBindingMap action_binding_to_ground_action;
        /// Whether the task is temporal (formalism::is_temporal): its transitions keep a temporal network.
        bool temporal;
        /// What some effect or timed initial literal adds (can_end).
        AddedFacts<GroundTag> added;
    };

    struct Evaluator
    {
        explicit Evaluator(const Definition& definition);

        Evaluator(const Evaluator&) = delete;
        Evaluator& operator=(const Evaluator&) = delete;
        Evaluator(Evaluator&&) = delete;
        Evaluator& operator=(Evaluator&&) = delete;
        ~Evaluator() = default;

        match_tree::MatchTreePtr<formalism::ActionVariant<GroundTag>> action_match_tree;
        ActionMatchTrees schema_match_trees;
        urd::Slots<Evaluation> evaluations;
        /// What it generates transitions in (transitions.hpp), shared with the lifted generator.
        TransitionWorkspace<GroundTag> transitions;
    };

    Impl(TaskPtr<GroundTag> task) : definition(std::make_shared<Definition>(std::move(task))), evaluator(*definition) {}

    Impl(std::shared_ptr<const Definition> definition_) : definition(std::move(definition_)), evaluator(*this->definition) {}

    MatchTree& schema_match_tree(formalism::ActionVariantView<LiftedTag> action)
    {
        // A schema from outside (a borrowed binding's): the task's repository holds it before it is read.
        if (!definition->task->repository()->contains(action.index()))
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to the task domain.");
        const auto it = evaluator.schema_match_trees.find(action);
        // Repository indices can collide across independent factories.
        if (it == evaluator.schema_match_trees.end() || &action.context() != &it->first.context())
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to the task domain.");
        return *it->second;
    }

    /// Whether the objects `objects` bind `action` to a ground action of the task: none if they do, else INAPPLICABLE (a
    /// tuple the ground task does not have). Foreign schemas or objects, or a wrong arity, throw invalid_argument.
    template<typename Objects>
    std::optional<ActionBindingStatus> admit(formalism::ActionVariantView<LiftedTag> action, Objects objects);

    /// The ground action a binding names (an interned row: its ground action; a row being built: the ground action of its
    /// interned row, invalid_argument if there is none).
    formalism::ActionVariantView<GroundTag> ground_action_of(formalism::ActionRowView binding)
    {
        const auto found = definition->action_binding_to_ground_action.find(binding);
        if (found == definition->action_binding_to_ground_action.end())
            throw std::invalid_argument("SuccessorGenerator: the binding is no ground action of the task.");
        return found->second;
    }

    formalism::ActionVariantView<GroundTag> ground_action_of(formalism::ActionRowBuilderView binding)
    {
        // A row being built names a ground action of the task by its values: its interned row's.
        auto checked = evaluator.transitions.buffers.draw<urd::data<ygg::Row<formalism::ActionVariant<LiftedTag>>>>();
        auto& lookup = *checked;
        lookup.relation = formalism::action_of(binding).index();
        lookup.values.clear();
        for (const auto value : binding.values())
            lookup.values.push_back(value);
        const auto row = definition->task->repository()->find(lookup);
        if (!row)
            throw std::invalid_argument("SuccessorGenerator: the binding is no ground action of the task.");
        return ground_action_of(*row);
    }

    /// The ground action of an interned action binding (TransitionPolicy::action_of).
    [[nodiscard]] formalism::ActionVariantView<GroundTag> ground_action(formalism::ActionRowView binding) const
    { return definition->action_binding_to_ground_action.at(binding); }

    // The operations SuccessorGenerator forwards to (successor_generator_impl.hpp).

    /// Validates the node and the filter's action: an enumeration generates the applicable actions.
    void evaluate(Evaluation& /*evaluation*/, const Source& node, const State& /*state*/, const ActionBindingFilter<GroundTag>& filter)
    {
        validate_task<GroundTag>(*this, node);
        if (filter.action.has_value())
            schema_match_tree(*filter.action);
    }

    /// Transitions read nothing of an evaluation.
    void select(Evaluation& /*evaluation*/) {}

    /// Calls `callback` with each applicable action the filter lets through, as its row, as the filter's action's match
    /// tree, or that of all actions, generates it.
    bool for_each_applicable_action_binding(const Evaluation& /*evaluation*/,
                                            const Source& node,
                                            const State& state,
                                            const ActionBindingFilter<GroundTag>& filter,
                                            const std::function<bool(ActionBindingView<GroundTag>)>& callback)
    {
        const auto stop = [&] { return filter.stop && filter.stop(); };
        if (stop())
            return false;
        const auto state_context = state_context_of(node, state);
        auto& tree = filter.action.has_value() ? schema_match_tree(*filter.action) : *evaluator.action_match_tree;
        return tree.generate(state_context,
                             [&](formalism::ActionVariantView<GroundTag> action)
                             {
                                 if (stop())
                                     return false;
                                 if (filter.accept && !filter.accept(formalism::row_of(action)))
                                     return true;
                                 assert(is_applicable(formalism::condition_of(action), state_context));
                                 return callback(formalism::row_of(action));
                             });
    }

    /// What a transition of `binding` binds: its ground action.
    template<formalism::ActionRowViewConcept Binding>
    formalism::ActionVariantView<GroundTag> transition_binding(Binding binding)
    { return ground_action_of(binding); }

    /// The ground generator keeps no statistics.
    [[nodiscard]] static std::optional<datalog::ProgramSummary> statistics() { return std::nullopt; }

    void absorb_statistics(const Impl& /*worker*/) {}

    [[nodiscard]] const TaskPtr<GroundTag>& task() const noexcept { return definition->task; }

    std::shared_ptr<const Definition> definition;
    Evaluator evaluator;
};

SuccessorGenerator<GroundTag>::Impl::Definition::Definition(TaskPtr<GroundTag> task_) :
    task(std::move(task_)),
    action_match_tree_prototype(match_tree::MatchTree<formalism::ActionVariant<GroundTag>>::create(
        formalism::ActionVariantViewList<GroundTag>(task->task().ground_actions().begin(), task->task().ground_actions().end()),
        task->repository())),
    action_binding_to_ground_action(),
    temporal(formalism::is_temporal(task->task())),
    added(added_facts_of(task->task()))
{
    auto schema_actions = urd::Map<formalism::ActionVariantView<LiftedTag>, formalism::ActionVariantViewList<GroundTag>> {};
    for (const auto action : task->task().domain().actions())
        schema_actions.try_emplace(action);
    for (const auto action : task->task().ground_actions())
    {
        const auto row = formalism::row_of(action);
        action_binding_to_ground_action.emplace(row, action);
        schema_actions.at(row.relation()).push_back(action);
    }
    for (auto& [schema, actions] : schema_actions)
        schema_match_tree_prototypes.emplace(schema,
                                             match_tree::MatchTree<formalism::ActionVariant<GroundTag>>::create(std::move(actions), task->repository()));
}

SuccessorGenerator<GroundTag>::Impl::Evaluator::Evaluator(const Definition& definition) :
    action_match_tree(definition.action_match_tree_prototype->make_worker()),
    evaluations(),
    transitions()
{
    for (const auto& [schema, tree] : definition.schema_match_tree_prototypes)
        schema_match_trees.emplace(schema, tree->make_worker());
}

template<typename Objects>
std::optional<ActionBindingStatus> SuccessorGenerator<GroundTag>::Impl::admit(formalism::ActionVariantView<LiftedTag> action, Objects objects)
{
    const auto& task = definition->task;
    schema_match_tree(action);
    if (objects.size() != action.arity())
        throw std::invalid_argument("SuccessorGenerator::check_action_binding(...): object count does not match action arity.");

    const auto indices = objects.base();
    const auto& source_repository = objects.context();
    const auto& target_repository = *task->repository();
    if (!std::ranges::all_of(indices, [&](const auto& value) { return source_repository.contains(value); })
        || !std::ranges::all_of(indices, [&](const auto& value) { return target_repository.contains(value); }))
        return ActionBindingStatus::INAPPLICABLE;
    if (!std::ranges::all_of(objects, [&](const auto& value) { return target_repository.contains(value); }))
        throw std::invalid_argument("SuccessorGenerator::check_action_binding(...): object does not belong to the task repository.");

    const auto constants = task->task().domain().constants();
    const auto task_objects = task->task().objects();
    const auto by_index = [](const auto view) { return view.index(); };
    for (const auto object : indices)
        if (!std::ranges::binary_search(constants, object, {}, by_index) && !std::ranges::binary_search(task_objects, object, {}, by_index))
            return ActionBindingStatus::INAPPLICABLE;

    auto checked = evaluator.transitions.buffers.draw<urd::data<ygg::Row<formalism::ActionVariant<LiftedTag>>>>();
    auto& lookup = *checked;
    lookup.relation = action.index();
    lookup.values.clear();
    for (const auto object : indices)
        lookup.values.push_back(object.value);
    const auto binding = task->repository()->find(lookup);
    if (!binding || !definition->action_binding_to_ground_action.contains(*binding))
        return ActionBindingStatus::INAPPLICABLE;
    return std::nullopt;
}

namespace
{
using GroundStateBuilder = UnextendedStateBuilder<GroundTag>;

}  // namespace

/// The ground transitions' policy (transitions.hpp): a ground action binds nothing (formalism::Binder<GroundTag>, an empty binding), so
/// an effect has one binding, in which it fires where its condition holds; the task grounder already dropped the durative
/// actions that can never end.
template<typename Impl>
struct TransitionPolicy<GroundTag, Impl>
{
    static formalism::Binder<GroundTag> binder(Impl& /*impl*/) { return formalism::Binder<GroundTag> {}; }

    /// The monitor's: the same (an empty binding needs no keeping apart).
    static formalism::Binder<GroundTag> monitor_binder(Impl& /*impl*/) { return formalism::Binder<GroundTag> {}; }

    /// The binding: always empty.

    static formalism::ActionVariantView<GroundTag> action_of(Impl& /*impl*/, formalism::ActionVariantView<GroundTag> action) { return action; }

    static formalism::ActionVariantView<GroundTag> action_of(Impl& impl, formalism::ActionRowView row) { return impl.ground_action(row); }

    template<typename Row>
    static void bind(formalism::Binder<GroundTag> /*binder*/, Row /*row*/)
    {
    }

    /// The walk's nodes: the formalism's.
    template<typename F>
    static decltype(auto) visit_action(Impl& /*impl*/, formalism::ActionVariantView<GroundTag> action, F f)
    {
        return std::visit([&](auto record) { return f(formalism::instantaneous_of(record)); }, action.variant());
    }

    template<typename Part>
    static auto end_node(Impl& /*impl*/, formalism::ActionVariantView<GroundTag> /*action*/, Part part)
    { return part.end(); }

    template<typename Part>
    static Part durative_node(Impl& /*impl*/, formalism::ActionVariantView<GroundTag> /*action*/, Part part)
    { return part; }

    template<typename F>
    static void for_each_static_binding(Impl& /*impl*/,
                                        formalism::Binder<GroundTag> /*binder*/,
                                        formalism::ActionVariantView<GroundTag> /*action*/,
                                        formalism::ConditionalEffectView<GroundTag> /*effect*/,
                                        F f)
    { f(); }

    template<typename Apply>
    static void for_each_firing_binding(Impl& /*impl*/,
                                        formalism::Binder<GroundTag> /*binder*/,
                                        formalism::ActionVariantView<GroundTag> /*action*/,
                                        formalism::ConditionalEffectView<GroundTag> effect,
                                        const ExtendedStateContext<GroundTag>& state,
                                        Apply apply)
    {
        if (is_applicable(effect.condition(), state))
            apply();
    }

    static auto intern(Impl& /*impl*/, formalism::ActionVariantView<GroundTag> action) { return formalism::row_of(action).index(); }

    /// A binding's admission (check_action_binding): a ground action of the task.
    template<formalism::ActionRowViewConcept Binding>
    static std::optional<ActionBindingStatus> admit(Impl& impl, Binding binding)
    { return impl.admit(formalism::action_of(binding), binding.objects()); }
};

}  // namespace tyr::planning

#include "../successor_generator_impl.hpp"

namespace tyr::planning
{

template class ApplicableActions<GroundTag>;
template class SuccessorGenerator<GroundTag>;

template ActionBindingStatus SuccessorGenerator<GroundTag>::check_action_binding(const ApplicableActions<GroundTag>& actions, formalism::ActionRowView binding);
template ActionBindingStatus SuccessorGenerator<GroundTag>::check_action_binding(const ApplicableActions<GroundTag>& actions,
                                                                                 formalism::ActionRowBuilderView binding);
template bool SuccessorGenerator<GroundTag>::generate_successor(const ApplicableActions<GroundTag>& actions,
                                                                formalism::ActionRowView binding,
                                                                const StateRepository<GroundTag>& repository,
                                                                SuccessorBuilder<DeterministicTag, GroundTag>& out);
template bool SuccessorGenerator<GroundTag>::generate_successor(const ApplicableActions<GroundTag>& actions,
                                                                formalism::ActionRowBuilderView binding,
                                                                const StateRepository<GroundTag>& repository,
                                                                SuccessorBuilder<DeterministicTag, GroundTag>& out);
template bool SuccessorGenerator<GroundTag>::generate_successor(const ApplicableActions<GroundTag>& actions,
                                                                formalism::ActionRowView binding,
                                                                const StateRepository<GroundTag>& repository,
                                                                SuccessorBuilder<DeterministicTag, GroundTag>& out,
                                                                ScheduleRecorder& recorder);
template bool SuccessorGenerator<GroundTag>::generate_successor(const ApplicableActions<GroundTag>& actions,
                                                                formalism::ActionRowBuilderView binding,
                                                                const StateRepository<GroundTag>& repository,
                                                                SuccessorBuilder<DeterministicTag, GroundTag>& out,
                                                                ScheduleRecorder& recorder);

template void
SuccessorGenerator<GroundTag>::generate_successor<NondeterministicTag, formalism::ActionRowView>(const ApplicableActions<GroundTag>& actions,
                                                                                                 formalism::ActionRowView binding,
                                                                                                 const StateRepository<GroundTag>& repository,
                                                                                                 SuccessorBuilder<NondeterministicTag, GroundTag>& out);
template void
SuccessorGenerator<GroundTag>::generate_successor<NondeterministicTag, formalism::ActionRowBuilderView>(const ApplicableActions<GroundTag>& actions,
                                                                                                        formalism::ActionRowBuilderView binding,
                                                                                                        const StateRepository<GroundTag>& repository,
                                                                                                        SuccessorBuilder<NondeterministicTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_end_successor<NondeterministicTag>(const Source& node,
                                                                                         const State& state,
                                                                                         std::uint32_t open,
                                                                                         const StateRepository<GroundTag>& repository,
                                                                                         SuccessorBuilder<NondeterministicTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_timed_literal_successor<NondeterministicTag>(const Source& node,
                                                                                                   const State& state,
                                                                                                   const StateRepository<GroundTag>& repository,
                                                                                                   SuccessorBuilder<NondeterministicTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<ProbabilisticTag, formalism::ActionRowView>(const ApplicableActions<GroundTag>& actions,
                                                                                                            formalism::ActionRowView binding,
                                                                                                            const StateRepository<GroundTag>& repository,
                                                                                                            SuccessorBuilder<ProbabilisticTag, GroundTag>& out);
template void
SuccessorGenerator<GroundTag>::generate_successor<ProbabilisticTag, formalism::ActionRowBuilderView>(const ApplicableActions<GroundTag>& actions,
                                                                                                     formalism::ActionRowBuilderView binding,
                                                                                                     const StateRepository<GroundTag>& repository,
                                                                                                     SuccessorBuilder<ProbabilisticTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_end_successor<ProbabilisticTag>(const Source& node,
                                                                                      const State& state,
                                                                                      std::uint32_t open,
                                                                                      const StateRepository<GroundTag>& repository,
                                                                                      SuccessorBuilder<ProbabilisticTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_timed_literal_successor<ProbabilisticTag>(const Source& node,
                                                                                                const State& state,
                                                                                                const StateRepository<GroundTag>& repository,
                                                                                                SuccessorBuilder<ProbabilisticTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<GeneralTag, formalism::ActionRowView>(const ApplicableActions<GroundTag>& actions,
                                                                                                      formalism::ActionRowView binding,
                                                                                                      const StateRepository<GroundTag>& repository,
                                                                                                      SuccessorBuilder<GeneralTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<GeneralTag, formalism::ActionRowBuilderView>(const ApplicableActions<GroundTag>& actions,
                                                                                                             formalism::ActionRowBuilderView binding,
                                                                                                             const StateRepository<GroundTag>& repository,
                                                                                                             SuccessorBuilder<GeneralTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_end_successor<GeneralTag>(const Source& node,
                                                                                const State& state,
                                                                                std::uint32_t open,
                                                                                const StateRepository<GroundTag>& repository,
                                                                                SuccessorBuilder<GeneralTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_timed_literal_successor<GeneralTag>(const Source& node,
                                                                                          const State& state,
                                                                                          const StateRepository<GroundTag>& repository,
                                                                                          SuccessorBuilder<GeneralTag, GroundTag>& out);

template void SuccessorGenerator<GroundTag>::generate_initial_successor<NondeterministicTag>(const Source& node,
                                                                                             const StateRepository<GroundTag>& repository,
                                                                                             SuccessorBuilder<NondeterministicTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_initial_successor<ProbabilisticTag>(const Source& node,
                                                                                          const StateRepository<GroundTag>& repository,
                                                                                          SuccessorBuilder<ProbabilisticTag, GroundTag>& out);
template void SuccessorGenerator<GroundTag>::generate_initial_successor<GeneralTag>(const Source& node,
                                                                                    const StateRepository<GroundTag>& repository,
                                                                                    SuccessorBuilder<GeneralTag, GroundTag>& out);

}
