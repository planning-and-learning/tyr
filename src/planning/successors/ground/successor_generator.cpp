// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/successor_buffers.hpp"
#include "tyr/planning/successors/successor_generator.hpp"

#include "../../nodes/metric.hpp"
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
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/invariant_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/firing.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/ground/match_tree/match_tree.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/task_utils.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <urd/repr/maps/std_map.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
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
using Builder = urd::builder<State<GroundTag>, StateRepository<GroundTag>>;
using Bindings = urd::Store<urd::sequence<formalism::ActionRowView>>;

void validate_task(const TaskPtr<GroundTag>& task, const Source& node)
{
    if (node.context().task() != task)
        throw std::invalid_argument("SuccessorGenerator: state belongs to a different task.");
}

}

template<>
struct SuccessorGenerator<GroundTag>::Impl
{
    using ActionBindingMap = urd::Store<urd::map<formalism::ActionRowView, formalism::ActionVariantView<GroundTag>>>;
    using ActionMatchTrees = urd::Store<urd::map<formalism::ActionVariantView<LiftedTag>, match_tree::MatchTreePtr<formalism::ActionVariant<GroundTag>>>>;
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
        formalism::ActionVariantViewList<GroundTag> applicable_actions;
        /// What it generates transitions in (transitions.hpp), shared with the lifted generator.
        TransitionWorkspace<GroundTag> transitions;
        /// The binding its effects are bound in: always empty (TransitionPolicy::binding).
        urd::flat_vector<urd::index<formalism::Object>> binding;
    };

    /// The ground generator finds applicable actions without Datalog: the execution context is not used.
    Impl(TaskPtr<GroundTag> task, ygg::ExecutionContextPtr /*execution_context*/) :
        definition(std::make_shared<Definition>(std::move(task))),
        evaluator(*definition)
    {
    }

    Impl(std::shared_ptr<const Definition> definition_, ygg::ExecutionContextPtr /*execution_context*/) :
        definition(std::move(definition_)),
        evaluator(*this->definition)
    {
    }

    MatchTree& schema_match_tree(formalism::ActionVariantView<LiftedTag> action)
    {
        const auto it = evaluator.schema_match_trees.find(action);
        // Repository indices can collide across independent factories.
        if (it == evaluator.schema_match_trees.end() || &action.context() != &it->first.context())
            throw std::invalid_argument("SuccessorGenerator: action schema does not belong to the task domain.");
        return *it->second;
    }

    /// The match tree of the action schema, or of all actions.
    MatchTree& match_tree(std::optional<formalism::ActionVariantView<LiftedTag>> action) { return action ? schema_match_tree(*action) : *evaluator.action_match_tree; }

    template<typename Objects>
    ActionBindingResult try_get_applicable_action_binding(const Source& node, formalism::ActionVariantView<LiftedTag> action, Objects objects);

    template<typename Callback>
    bool for_each_applicable_action(const Source& node, MatchTree& tree, Callback&& callback)
    {
        return for_each_applicable_action(node, tree, [](auto) { return true; }, std::forward<Callback>(callback), [] { return false; });
    }

    template<typename Accept, typename Callback, typename Stop>
    bool for_each_applicable_action(const Source& node, MatchTree& tree, Accept accept, Callback callback, Stop stop)
    {
        if (stop())
            return false;
        const auto source_state = node.state().unpack();
        const auto state_context = state_context_of(node, source_state);
        tree.generate(state_context, evaluator.applicable_actions);
        for (const auto action : evaluator.applicable_actions)
        {
            if (stop())
                return false;
            if (!accept(action))
                continue;
            assert(is_applicable(formalism::condition_of(action), state_context));
            // A durative action's effects read ?duration, which its transition fixes: the transition checks them.
            if (!definition->temporal)
            {
                if (!collect(action, state_context, evaluator.transitions.happening.effects, evaluator.transitions.families))
                    continue;
            }
            if (!callback(action))
                return false;
        }
        return true;
    }



    /// The ground action a binding names (an interned row: its ground action; a row being built: the ground action of its
    /// interned row, invalid_argument if there is none).
    template<formalism::ActionRowViewConcept Binding>
    formalism::ActionVariantView<GroundTag> ground_action_of(Binding binding)
    {
        if constexpr (std::same_as<Binding, formalism::ActionRowView>)
        {
            const auto found = definition->action_binding_to_ground_action.find(binding);
            if (found == definition->action_binding_to_ground_action.end())
                throw std::invalid_argument("SuccessorGenerator: the binding is no ground action of the task.");
            return found->second;
        }
        else
        {
            // A row being built names a ground action of the task by its values: its interned row's.
            auto checked = evaluator.transitions.buffers.draw<urd::data<ygg::Row<formalism::ActionVariant<LiftedTag>>>>();
            auto& lookup = *checked;
            lookup.relation = action_of(binding).index();
            lookup.values.clear();
            for (const auto value : binding.values())
                lookup.values.push_back(value);
            const auto row = definition->task->repository()->find(lookup);
            if (!row)
                throw std::invalid_argument("SuccessorGenerator: the binding is no ground action of the task.");
            return ground_action_of(*row);
        }
    }

    /// The core: writes the successor of `node` by `action` into `out_state`, without axiom closure. An action with several
    /// outcomes or happenings has no single successor state.
    Accumulators generate(const Source& node, formalism::ActionVariantView<GroundTag> action, Builder& out_state, StateDelta& out_delta)
    {
        if (formalism::is_durative(action))
            throw std::logic_error("SuccessorGenerator: a durative action in a task that is not temporal (it declares neither :durative-actions nor "
                                   ":timed-initial-literals).");
        const auto source_state = node.state().unpack();
        const auto state_context = state_context_of(node, source_state);
        // Enumeration checked that its effects are compatible.
        auto& transitions = evaluator.transitions;
        static_cast<void>(collect(action, state_context, transitions.happening.effects, transitions.families));
        const auto accumulators = apply_fired_effects(state_context, transitions.happening.effects, out_state, out_delta);
        evaluator.transitions.scheduled = true;
        return accumulators;
    }

    /// The ground action of an action binding (SuccessorGenerator::ground_action).
    [[nodiscard]] formalism::ActionVariantView<GroundTag> ground_action(formalism::ActionRowView binding) const
    { return definition->action_binding_to_ground_action.at(binding); }

    // The operations SuccessorGenerator forwards to (successor_generator_impl.hpp).

    template<formalism::ActionRowViewConcept Binding>
    ActionBindingStatus check_action_binding(const Source& node, Binding binding)
    { return try_get_applicable_action_binding(node, action_of(binding), binding.template resolve<formalism::Object>()).status; }

    void validate_action_binding(ActionBindingView<GroundTag> binding)
    {
        const auto& repository = *definition->task->repository();
        if (!repository.contains(binding))
            throw std::invalid_argument("SuccessorGenerator: action binding does not belong to the task repository.");
        if (definition->action_binding_to_ground_action.contains(binding))
            return;
        const auto action = binding.relation();
        schema_match_tree(action);
        const auto objects = binding.template resolve<formalism::Object>();
        if (objects.size() != action.arity())
            throw std::invalid_argument("SuccessorGenerator: object count does not match action arity.");
        if (!std::ranges::all_of(objects, [&](const auto& value) { return repository.contains(value); }))
            throw std::invalid_argument("SuccessorGenerator: object does not belong to the task repository.");
    }

    /// Validates the node and the filter's schema: the ground generator evaluates nothing ahead (its match trees find the
    /// applicable actions when they are enumerated).
    void evaluate(const Source& node, const ActionBindingFilter<GroundTag>& filter)
    {
        validate_task(definition->task, node);
        if (filter.action.has_value())
            schema_match_tree(*filter.action);
    }

    bool for_each_applicable_action_binding(const Source& node,
                                            const ActionBindingFilter<GroundTag>& filter,
                                            const std::function<bool(ActionBindingView<GroundTag>)>& callback)
    {
        auto& tree = filter.action.has_value() ? schema_match_tree(*filter.action) : *evaluator.action_match_tree;
        return for_each_applicable_action(
            node,
            tree,
            [&](const auto candidate) { return !filter.accept || filter.accept(formalism::row_of(candidate)); },
            [&](const auto candidate) { return callback(formalism::row_of(candidate)); },
            [&] { return filter.stop && filter.stop(); });
    }

    /// generate() of the ground action a binding names.
    template<formalism::ActionRowViewConcept Binding>
    Accumulators generate(const Source& node, Binding binding, Builder& out_state, StateDelta& out_delta)
    { return generate(node, ground_action_of(binding), out_state, out_delta); }

    /// What a transition of `binding` binds: its ground action.
    template<formalism::ActionRowViewConcept Binding>
    formalism::ActionVariantView<GroundTag> transition_binding(Binding binding)
    { return ground_action_of(binding); }

    /// The ground generator keeps no statistics.
    void print_summary(size_t /*verbosity*/) const {}

    std::shared_ptr<const Definition> definition;
    Evaluator evaluator;
};

SuccessorGenerator<GroundTag>::Impl::Definition::Definition(TaskPtr<GroundTag> task_) :
    task(std::move(task_)),
    action_match_tree_prototype(match_tree::MatchTree<formalism::ActionVariant<GroundTag>>::create(
        formalism::ActionVariantViewList<GroundTag>(task->task().ground_actions().begin(), task->task().ground_actions().end()),
        task->repository())),
    action_binding_to_ground_action(),
    temporal(formalism::is_temporal(task->task()))
{
    auto schema_actions = urd::Store<urd::map<formalism::ActionVariantView<LiftedTag>, formalism::ActionVariantViewList<GroundTag>>> {};
    for (const auto action : task->task().domain().actions())
        schema_actions.try_emplace(action);
    for (const auto action : task->task().ground_actions())
    {
        const auto row = formalism::row_of(action);
        action_binding_to_ground_action.emplace(row, action);
        schema_actions.at(row.relation()).push_back(action);
    }
    for (auto& [schema, actions] : schema_actions)
        schema_match_tree_prototypes.emplace(schema, match_tree::MatchTree<formalism::ActionVariant<GroundTag>>::create(std::move(actions), task->repository()));
}

SuccessorGenerator<GroundTag>::Impl::Evaluator::Evaluator(const Definition& definition) :
    action_match_tree(definition.action_match_tree_prototype->make_worker()),
    applicable_actions(),
    transitions()
{
    for (const auto& [schema, tree] : definition.schema_match_tree_prototypes)
        schema_match_trees.emplace(schema, tree->make_worker());
}

template<typename Objects>
ActionBindingResult
SuccessorGenerator<GroundTag>::Impl::try_get_applicable_action_binding(const Source& node, formalism::ActionVariantView<LiftedTag> action, Objects objects)
{
    const auto& task = definition->task;
    validate_task(task, node);
    schema_match_tree(action);
    if (objects.size() != action.arity())
        throw std::invalid_argument("SuccessorGenerator::check_action_binding(...): object count does not match action arity.");

    const auto indices = objects.base();
    const auto& source_repository = objects.context();
    const auto& target_repository = *task->repository();
    if (!std::ranges::all_of(indices, [&](const auto& value) { return source_repository.contains(value); })
        || !std::ranges::all_of(indices, [&](const auto& value) { return target_repository.contains(value); }))
        return { ActionBindingStatus::INAPPLICABLE, std::nullopt };
    if (!std::ranges::all_of(objects, [&](const auto& value) { return target_repository.contains(value); }))
        throw std::invalid_argument("SuccessorGenerator::check_action_binding(...): object does not belong to the task repository.");

    const auto constants = task->task().domain().constants();
    const auto task_objects = task->task().objects();
    const auto by_index = [](const auto view) { return view.index(); };
    for (const auto object : indices)
        if (!std::ranges::binary_search(constants, object, {}, by_index) && !std::ranges::binary_search(task_objects, object, {}, by_index))
            return { ActionBindingStatus::INAPPLICABLE, std::nullopt };

    auto checked = evaluator.transitions.buffers.draw<urd::data<ygg::Row<formalism::ActionVariant<LiftedTag>>>>();
    auto& lookup = *checked;
    lookup.relation = action.index();
    lookup.values.clear();
    for (const auto object : indices)
        lookup.values.push_back(object.value);
    const auto binding = task->repository()->find(lookup);
    if (!binding)
        return { ActionBindingStatus::INAPPLICABLE, std::nullopt };
    const auto found = definition->action_binding_to_ground_action.find(*binding);
    if (found == definition->action_binding_to_ground_action.end())
        return { ActionBindingStatus::INAPPLICABLE, std::nullopt };
    const auto source_state = node.state().unpack();
    const auto state = state_context_of(node, source_state);
    if (!is_applicable(formalism::condition_of(found->second), state) || !collect(found->second, state, evaluator.transitions.happening.effects, evaluator.transitions.families))
        return { ActionBindingStatus::INAPPLICABLE, std::nullopt };
    return { ActionBindingStatus::APPLICABLE, binding };
}

namespace
{
using GroundStateBuilder = urd::builder<State<GroundTag>, StateRepository<GroundTag>>;

}  // namespace

/// The ground transitions' policy (transitions.hpp): a ground action binds nothing (GroundBinder, an empty binding), so
/// an effect has one binding, in which it fires where its condition holds; the task grounder already dropped the durative
/// actions that can never end.
template<typename Impl_>
struct TransitionPolicy<GroundTag, Impl_>
{
    using Kind = GroundTag;
    using Binder = GroundBinder;
    using Impl = Impl_;

    static Binder binder(Impl& /*impl*/) { return Binder {}; }

    /// The monitor's: the same (an empty binding needs no keeping apart).
    static Binder monitor_binder(Impl& /*impl*/) { return Binder {}; }

    /// The binding: always empty.
    static urd::flat_vector<urd::index<formalism::Object>>& binding(Impl& impl, Binder /*binder*/) { return impl.evaluator.binding; }

    static formalism::ActionVariantView<GroundTag> action_of(Impl& /*impl*/, formalism::ActionVariantView<GroundTag> action) { return action; }

    static formalism::ActionVariantView<GroundTag> action_of(Impl& impl, formalism::ActionRowView row) { return impl.ground_action(row); }

    template<typename Row>
    static void bind(Binder /*binder*/, Row /*row*/)
    {
    }

    template<typename F>
    static void for_each_static_binding(Impl& /*impl*/,
                                        Binder /*binder*/,
                                        formalism::ActionVariantView<GroundTag> /*action*/,
                                        formalism::ConditionalEffectView<GroundTag> /*effect*/,
                                        F&& f)
    { f(); }

    template<typename Apply>
    static void for_each_firing_binding(Impl& /*impl*/,
                                        Binder /*binder*/,
                                        formalism::ActionVariantView<GroundTag> /*action*/,
                                        formalism::ConditionalEffectView<GroundTag> effect,
                                        const StateContext<GroundTag>& state,
                                        Apply&& apply)
    {
        if (is_applicable(effect.condition(), state))
            apply();
    }

    static urd::flat_optional<ActionRowKey> label_binding(formalism::ActionVariantView<GroundTag> action)
    { return urd::flat_optional<ActionRowKey>(formalism::row_of(action).index()); }

    static auto intern(Impl& /*impl*/, formalism::ActionVariantView<GroundTag> action) { return formalism::row_of(action).index(); }

    template<typename Part>
    static bool can_end(Impl& /*impl*/, Binder /*binder*/, Part /*part*/, const StateContext<GroundTag>& /*context*/)
    { return true; }

    template<typename Out>
    static void finish(Impl& /*impl*/,
                       Out& /*out*/,
                       const NodeBuilderView<GroundTag>& /*node*/,
                       formalism::ActionVariantView<GroundTag> /*binding*/,
                       const urd::data<Transition>& /*label*/)
    {
    }
};

}  // namespace tyr::planning

#include "../successor_generator_impl.hpp"

namespace tyr::planning
{

template class ApplicableActions<GroundTag>;
template class SuccessorGenerator<GroundTag>;

template ActionBindingStatus SuccessorGenerator<GroundTag>::check_action_binding(const ApplicableActions<GroundTag>& actions, formalism::ActionRowView binding);
template ActionBindingStatus SuccessorGenerator<GroundTag>::check_action_binding(const ApplicableActions<GroundTag>& actions, formalism::ActionRowBuilderView binding);
template bool
SuccessorGenerator<GroundTag>::generate_successor(const ApplicableActions<GroundTag>& actions, formalism::ActionRowView binding, SuccessorBuilder<DeterministicTag, GroundTag>& out);
template bool SuccessorGenerator<GroundTag>::generate_successor(const ApplicableActions<GroundTag>& actions,
                                                                formalism::ActionRowBuilderView binding,
                                                                SuccessorBuilder<DeterministicTag, GroundTag>& out);
template bool SuccessorGenerator<GroundTag>::generate_successor(const ApplicableActions<GroundTag>& actions,
                                                                formalism::ActionRowView binding,
                                                                SuccessorBuilder<DeterministicTag, GroundTag>& out,
                                                                ScheduleRecorder& recorder);
template bool SuccessorGenerator<GroundTag>::generate_successor(const ApplicableActions<GroundTag>& actions,
                                                                formalism::ActionRowBuilderView binding,
                                                                SuccessorBuilder<DeterministicTag, GroundTag>& out,
                                                                ScheduleRecorder& recorder);

template void SuccessorGenerator<GroundTag>::generate_successor<NondeterministicTag, formalism::ActionRowView>(
    const ApplicableActions<GroundTag>& actions,
    formalism::ActionRowView binding,
    urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<NondeterministicTag, formalism::ActionRowBuilderView>(
    const ApplicableActions<GroundTag>& actions,
    formalism::ActionRowBuilderView binding,
    urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_end_successor<NondeterministicTag>(
    const Source& node,
    std::uint32_t open,
    urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_timed_literal_successor<NondeterministicTag>(
    const Source& node,
    urd::builder<Successor<NondeterministicTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<ProbabilisticTag, formalism::ActionRowView>(
    const ApplicableActions<GroundTag>& actions,
    formalism::ActionRowView binding,
    urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<ProbabilisticTag, formalism::ActionRowBuilderView>(
    const ApplicableActions<GroundTag>& actions,
    formalism::ActionRowBuilderView binding,
    urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void
SuccessorGenerator<GroundTag>::generate_end_successor<ProbabilisticTag>(const Source& node,
                                                                        std::uint32_t open,
                                                                        urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_timed_literal_successor<ProbabilisticTag>(
    const Source& node,
    urd::builder<Successor<ProbabilisticTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<GeneralTag, formalism::ActionRowView>(
    const ApplicableActions<GroundTag>& actions,
    formalism::ActionRowView binding,
    urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);
template void SuccessorGenerator<GroundTag>::generate_successor<GeneralTag, formalism::ActionRowBuilderView>(
    const ApplicableActions<GroundTag>& actions,
    formalism::ActionRowBuilderView binding,
    urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);
template void
SuccessorGenerator<GroundTag>::generate_end_successor<GeneralTag>(const Source& node,
                                                                  std::uint32_t open,
                                                                  urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);
template void
SuccessorGenerator<GroundTag>::generate_timed_literal_successor<GeneralTag>(const Source& node,
                                                                            urd::builder<Successor<GeneralTag, GroundTag>, StateRepository<GroundTag>>& out);

}
