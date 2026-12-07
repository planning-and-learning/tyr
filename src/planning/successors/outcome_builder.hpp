// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_OUTCOME_BUILDER_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_OUTCOME_BUILDER_HPP_

#include "outcome_distributions.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/planning/successors/effect_binder.hpp"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <span>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

/// An outcome of a choice of `action` nature may pick (its effects), for one binding of the choice's variables (a range of
/// the builder's objects: the action binding followed by the objects of the variables of the choice and the choices it is
/// nested in; empty for a ground action).
template<TaskKind Kind>
struct OutcomePick
{
    formalism::ActionVariantView<Kind> action;
    formalism::ConditionalEffectListView<Kind> effects;
    OutcomeRange binding;
};

/// Builds the set of distributions of an action binding in a state: the instances of a choice that fire are the bindings
/// of its variables (prefixes of its effects' completed bindings) for which an effect of its outcomes, or of their nested
/// choices, fires in the state, as `for_each_effect_binding` reports them (a ground choice has no variables: one instance,
/// where an effect fires); an instance where nothing fires changes nothing and is left out. Instances are taken in the
/// order of their objects. The bindings are pooled (urd sequences), valid until the next clear().
template<TaskKind Kind>
class OutcomeBuilder
{
public:
    void clear() noexcept
    {
        m_objects.clear();
        m_instances.clear();
    }

    [[nodiscard]] std::span<const urd::index<formalism::Object>> binding(OutcomeRange range) const noexcept
    { return std::span<const urd::index<formalism::Object>>(m_objects).subspan(range.begin, range.end - range.begin); }

    /// The set of distributions of `choices` of `action` (its own, or a durative action's end choices) for the action
    /// binding in `binding` (which `for_each_effect_binding` extends and restores).
    template<typename Choices, typename ForEachEffectBinding>
    OutcomeRange build(OutcomeDistributions<OutcomePick<Kind>>& distributions,
                       formalism::ActionVariantView<Kind> action,
                       Choices choices,
                       urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat>& binding,
                       ForEachEffectBinding& for_each_effect_binding)
    {
        const auto action_binding = append(binding, binding.size());
        return build_choices(distributions, action, choices, action_binding, binding, for_each_effect_binding);
    }

private:
    /// Appends the first `arity` objects of `binding` to the pooled objects.
    OutcomeRange append(const urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat>& binding, std::size_t arity)
    {
        const auto begin = static_cast<std::uint32_t>(m_objects.size());
        for (std::size_t i = 0; i < arity; ++i)
            m_objects.push_back(binding[i]);
        return OutcomeRange { begin, static_cast<std::uint32_t>(m_objects.size()) };
    }

    /// Calls `f(effect)` for each flat conditional effect of the outcome and of the outcomes of its nested choices.
    template<typename Outcome, typename F>
    static void for_each_outcome_effect(Outcome outcome, F& f)
    {
        for (const auto effect : outcome.effects())
            f(effect);
        for (const auto choice : outcome.choices())
            urd::visit_view(choice,
                            [&](auto nested_choice)
                            {
                                for (const auto nested : nested_choice.outcomes())
                                    for_each_outcome_effect(nested, f);
                            });
    }

    template<typename Choices, typename ForEachEffectBinding>
    OutcomeRange build_choices(OutcomeDistributions<OutcomePick<Kind>>& distributions,
                               formalism::ActionVariantView<Kind> action,
                               Choices choices,
                               OutcomeRange enclosing,
                               urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat>& binding,
                               ForEachEffectBinding& for_each_effect_binding)
    {
        const auto action_arity = binding.size();
        auto result = distributions.unit();
        for (const auto element : choices)
            urd::visit_view(
                element,
                [&]<typename C>(C choice)
                {
                    const auto choice_arity = action_arity + arity_of(choice);
                    const auto objects_of = [&](OutcomeRange range) { return binding_view(range); };

                    // The instances: the prefixes of the subtree's firing effect bindings that extend the enclosing binding.
                    const auto base = m_instances.size();
                    auto collect = [&](formalism::ConditionalEffectView<Kind> effect)
                    {
                        for_each_effect_binding(effect,
                                                [&]
                                                {
                                                    if (!std::ranges::equal(std::span(binding.data(), enclosing.end - enclosing.begin), objects_of(enclosing)))
                                                        return;
                                                    m_instances.push_back(append(binding, choice_arity));
                                                });
                    };
                    for (const auto outcome : choice.outcomes())
                        for_each_outcome_effect(outcome, collect);
                    const auto instances = std::span<OutcomeRange>(m_instances).subspan(base);
                    const auto less = [&](OutcomeRange a, OutcomeRange b) { return std::ranges::lexicographical_compare(objects_of(a), objects_of(b)); };
                    const auto same = [&](OutcomeRange a, OutcomeRange b) { return std::ranges::equal(objects_of(a), objects_of(b)); };
                    std::ranges::sort(instances, less);
                    const auto unique_end = std::ranges::unique(instances, same).begin();
                    m_instances.resize(base + static_cast<std::size_t>(unique_end - instances.begin()));

                    const auto end = m_instances.size();
                    for (auto i = base; i < end; ++i)
                    {
                        const auto instance = m_instances[i];
                        const auto operands = distributions.begin_operands();
                        for (const auto outcome : choice.outcomes())
                        {
                            // Sequenced: both build into the arena.
                            const auto nested = build_choices(distributions, action, outcome.choices(), instance, binding, for_each_effect_binding);
                            const auto picked = distributions.single(OutcomePick<Kind> { action, outcome.effects(), instance });
                            distributions.push_operand(distributions.product(picked, nested));
                        }
                        // A oneof: any of its outcomes; a probabilistic effect: each by its probability.
                        if constexpr (formalism::is_probabilistic_effect_record<typename urd::view_kind<C>::type>)
                            result = distributions.product(result, distributions.mixture_of_operands(operands, choice.probabilities()));
                        else
                            result = distributions.product(result, distributions.union_of_operands(operands));
                    }
                    m_instances.resize(base);
                });
        return result;
    }

    [[nodiscard]] std::span<const urd::index<formalism::Object>> binding_view(OutcomeRange range) const noexcept { return binding(range); }

    /// The number of a choice's variables (a ground choice has none).
    template<typename Choice>
    static std::size_t arity_of(Choice choice)
    {
        if constexpr (std::same_as<Kind, LiftedTag>)
            return choice.arity();
        else
            return 0;
    }

    /// The objects of the bindings handed out (the action binding and the choices' instances): only appended during a
    /// build, so that ranges stay valid.
    urd::Store<urd::sequence<urd::index<formalism::Object>>> m_objects;
    /// The instances of the choices being built, a stack (nested choices push and pop theirs above).
    urd::Store<urd::sequence<OutcomeRange>> m_instances;
};

}

#endif
