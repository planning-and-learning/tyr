// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_OUTCOME_DISTRIBUTIONS_HPP_
#define TYR_SRC_PLANNING_OUTCOME_DISTRIBUTIONS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/environment_actions.hpp"
#include "tyr/formalism/planning/one_of_effect_view.hpp"
#include "tyr/formalism/planning/outcome_view.hpp"
#include "tyr/formalism/planning/probabilistic_effect_view.hpp"
#include "tyr/planning/accumulators.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/environments/general/successors/successor_builder.hpp"
#include "tyr/planning/environments/nondeterministic/successors/outcome_node_builder.hpp"
#include "tyr/planning/environments/successors/outcome_node_builder.hpp"
#include "tyr/planning/environments/successors/successor_builder.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/metric.hpp"
#include "tyr/planning/nodes/unextended_node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/unextended_state_view.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_builder.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <urd/elements/children.hpp>
#include <urd/elements/content.hpp>
#include <urd/elements/handle.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/builder.hpp>

namespace tyr::planning
{

/// A range of entries of one of OutcomeDistributions' buffers: a slice that other ranges may share. The buffers only
/// grow while a set is built, and a union or a mixture reuses the ranges of its operands (their joints, their picks)
/// instead of copying them, which is why the sets are ranges into shared buffers and not rows of a CSR store
/// (urd::repr::Jagged), whose rows each own their elements.
struct OutcomeRange
{
    std::uint32_t begin = 0;
    std::uint32_t end = 0;
};

/// The set of distributions applying an action draws from (an adversary picks a distribution, chance draws a joint
/// outcome from it), built from the choices that fire: side-by-side choices are independent (their sets multiply), a
/// oneof's outcomes are the union of their sets, and a probabilistic effect's are mixed, one distribution per strategy (a
/// distribution of each outcome's set, weighted by its probability). A joint outcome is the outcomes picked on its way
/// (picks of type Pick: a ground outcome, or a lifted outcome with its choice's binding), applied with the action's own
/// effects. Exact for any nesting: an adversary that sees chance's draw picks per chance branch, which is one strategy.
///
/// The storage is pooled (urd sequences, OutcomeRange slices of them shared between sets): clear() keeps the buffers, so
/// building allocates nothing once they have grown.
/// The distributions are read through `distributions(set)`, `joints(distribution)` and `picks(joint)`, valid until the
/// next clear().
template<typename Pick>
class OutcomeDistributions
{
public:
    /// A joint outcome: its probability and its picks (a range of the picks).
    struct Joint
    {
        ygg::float_t probability = 1;
        OutcomeRange picks;
    };

    /// A distribution is a range of joints; a set of distributions a range of distributions.
    using Distribution = OutcomeRange;
    using Set = OutcomeRange;

    void clear() noexcept
    {
        m_picks.clear();
        m_joints.clear();
        m_distributions.clear();
        m_operands.clear();
    }

    [[nodiscard]] std::span<const Distribution> distributions(Set set) const noexcept { return slice(m_distributions, set); }

    [[nodiscard]] std::span<const Joint> joints(Distribution distribution) const noexcept { return slice(m_joints, distribution); }

    [[nodiscard]] std::span<const Pick> picks(const Joint& joint) const noexcept { return slice(m_picks, joint.picks); }

    /// The set of one distribution of one joint outcome with no picks (nothing chosen).
    Set unit()
    {
        const auto picks = OutcomeRange { size(m_picks.size()), size(m_picks.size()) };
        return wrap(picks);
    }

    /// The set of one distribution of one joint outcome that picks `pick`.
    Set single(Pick pick)
    {
        const auto begin = size(m_picks.size());
        m_picks.push_back(pick);
        return wrap(OutcomeRange { begin, size(m_picks.size()) });
    }

    /// Each distribution of `first` with each of `second`, as the distribution of their joint outcomes (independent).
    Set product(Set first, Set second)
    {
        if (is_unit(first))
            return second;
        if (is_unit(second))
            return first;
        const auto begin = size(m_distributions.size());
        for (auto d1 = first.begin; d1 < first.end; ++d1)
            for (auto d2 = second.begin; d2 < second.end; ++d2)
            {
                const auto joints_begin = size(m_joints.size());
                const auto first_joints = m_distributions[d1];
                const auto second_joints = m_distributions[d2];
                for (auto j1 = first_joints.begin; j1 < first_joints.end; ++j1)
                    for (auto j2 = second_joints.begin; j2 < second_joints.end; ++j2)
                    {
                        const auto a = m_joints[j1];
                        const auto b = m_joints[j2];
                        const auto picks_begin = size(m_picks.size());
                        for (auto p = a.picks.begin; p < a.picks.end; ++p)
                            m_picks.push_back(Pick(m_picks[p]));
                        for (auto p = b.picks.begin; p < b.picks.end; ++p)
                            m_picks.push_back(Pick(m_picks[p]));
                        m_joints.push_back(Joint { a.probability * b.probability, OutcomeRange { picks_begin, size(m_picks.size()) } });
                    }
                m_distributions.push_back(Distribution { joints_begin, size(m_joints.size()) });
            }
        return Set { begin, size(m_distributions.size()) };
    }

    /// The operands of a choice: the sets of its outcomes, pushed above those of enclosing choices (a stack: nested choices
    /// push and combine theirs in between). `begin_operands()` gives the base to combine from.
    [[nodiscard]] std::size_t begin_operands() const noexcept { return m_operands.size(); }

    void push_operand(Set set) { m_operands.push_back(set); }

    /// The union of the operands from `base` (a oneof: the adversary picks the outcome, then one of its distributions),
    /// popping them.
    Set union_of_operands(std::size_t base)
    {
        const auto begin = size(m_distributions.size());
        for (auto i = base; i < m_operands.size(); ++i)
        {
            const auto set = m_operands[i];
            for (auto d = set.begin; d < set.end; ++d)
            {
                const auto distribution = m_distributions[d];  // a copy: pushing may reallocate
                m_distributions.push_back(distribution);
            }
        }
        m_operands.resize(base);
        return Set { begin, size(m_distributions.size()) };
    }

    /// The mixtures of the operands from `base` with `probabilities` (a probabilistic effect: one distribution per
    /// strategy, a distribution of each operand, its joints weighted by the operand's probability), popping them.
    Set mixture_of_operands(std::size_t base, std::span<const ygg::float_t> probabilities)
    {
        const auto begin = size(m_distributions.size());
        const auto count = m_operands.size() - base;
        m_strategy.assign(count, 0);
        while (true)
        {
            const auto joints_begin = size(m_joints.size());
            for (std::size_t o = 0; o < count; ++o)
            {
                const auto distribution = m_distributions[m_operands[base + o].begin + m_strategy[o]];
                for (auto j = distribution.begin; j < distribution.end; ++j)
                {
                    const auto joint = m_joints[j];
                    m_joints.push_back(Joint { joint.probability * probabilities[o], joint.picks });
                }
            }
            m_distributions.push_back(Distribution { joints_begin, size(m_joints.size()) });

            // The next strategy (an odometer over the operands' distributions).
            auto o = std::size_t { 0 };
            while (o < count && ++m_strategy[o] == m_operands[base + o].end - m_operands[base + o].begin)
                m_strategy[o++] = 0;
            if (o == count)
                break;
        }
        m_operands.resize(base);
        return Set { begin, size(m_distributions.size()) };
    }

private:
    template<typename T>
    static std::span<const T> slice(const urd::Sequence<T>& values, OutcomeRange range) noexcept
    { return std::span<const T>(values).subspan(range.begin, range.end - range.begin); }

    [[nodiscard]] static std::uint32_t size(std::size_t value) noexcept { return static_cast<std::uint32_t>(value); }

    /// Whether the set is one distribution of one joint outcome with no picks.
    [[nodiscard]] bool is_unit(Set set) const noexcept
    {
        if (set.end - set.begin != 1)
            return false;
        const auto distribution = m_distributions[set.begin];
        return distribution.end - distribution.begin == 1 && m_joints[distribution.begin].picks.begin == m_joints[distribution.begin].picks.end;
    }

    /// The set of one distribution of one joint outcome with `picks`.
    Set wrap(OutcomeRange picks)
    {
        const auto joint = size(m_joints.size());
        m_joints.push_back(Joint { 1, picks });
        const auto distribution = size(m_distributions.size());
        m_distributions.push_back(Distribution { joint, joint + 1 });
        return Set { distribution, distribution + 1 };
    }

    urd::Sequence<Pick> m_picks;
    urd::Sequence<Joint> m_joints;
    urd::Sequence<Distribution> m_distributions;
    urd::Sequence<Set> m_operands;
    urd::Sequence<std::uint32_t> m_strategy;
};

/// Writes into `out` (of `repository`'s states) the successor in environment E labeled `label` of the set of distributions
/// `set`: each joint outcome an outcome that `make(picks, outcome)` fills (its node: the transition applied with the
/// picked outcomes), returning whether it is valid (false: the happening does not fit the state's temporal network, the
/// outcome fails; whether a running durative action's over-all condition holds is the axiom step's to say); equal
/// outcomes merged. In the general environment, a distribution per distribution of the set; in
/// the nondeterministic one, the one outcome of each (chance draws nothing there); in the probabilistic one, the outcomes
/// of the single distribution (no adversary picks there). Nothing to pick from if `fires(picks)` says the effects
/// conflict in some joint outcome, or if every outcome fails (the transition is not applicable). A set that does not have
/// the environment's shape is a task the environment does not fit (require): std::logic_error.
template<NatureEnvironment E, TaskKind Kind, typename Label, typename Pick, typename Fires, typename Make>
void write_successor(SuccessorBuilder<E, Kind>& out,
                     const StateRepository<Kind>& repository,
                     const Label& label,
                     const OutcomeDistributions<Pick>& distributions,
                     OutcomeRange set,
                     Fires fires,
                     Make make)
{
    start_successor(out, repository, label);

    for (const auto distribution : distributions.distributions(set))
        for (const auto& joint : distributions.joints(distribution))
            if (!fires(distributions.picks(joint)))
                return;

    auto any_valid = false;
    if constexpr (std::same_as<E, GeneralTag>)
    {
        for (const auto distribution : distributions.distributions(set))
        {
            auto& outcomes = urd::builder_of(out.distributions.emplace_back(), repository.builders()).outcomes;
            for (const auto& joint : distributions.joints(distribution))
            {
                const auto valid = add_outcome<E>(repository, outcomes, joint.probability, distributions.picks(joint), make);
                any_valid = any_valid || valid;
            }
        }
    }
    else if constexpr (std::same_as<E, NondeterministicTag>)
    {
        for (const auto distribution : distributions.distributions(set))
        {
            const auto joints = distributions.joints(distribution);
            if (joints.size() != 1)
                throw std::logic_error("successors: chance draws an outcome, which the nondeterministic environment does not model.");
            const auto valid = add_outcome<E>(repository, out.outcomes, joints.front().probability, distributions.picks(joints.front()), make);
            any_valid = any_valid || valid;
        }
    }
    else
    {
        const auto alternatives = distributions.distributions(set);
        if (alternatives.size() != 1)
            throw std::logic_error("successors: an adversary picks an outcome, which the probabilistic environment does not model.");
        for (const auto& joint : distributions.joints(alternatives.front()))
        {
            const auto valid = add_outcome<E>(repository, out.outcomes, joint.probability, distributions.picks(joint), make);
            any_valid = any_valid || valid;
        }
    }
    if (!any_valid)
        clear_outcomes(out);
}

/// The deterministic successor a transition's single outcome is written into (the shape of the deterministic environment:
/// SuccessorBuilder<DeterministicTag, Kind>, pointed to), and whether the transition happens: what the outcome environments' code writes where nature picks
/// nothing (write_successor below).
template<TaskKind Kind>
struct DeterministicOutcome
{
    SuccessorBuilder<DeterministicTag, Kind>* successor;
    bool written;
};

/// Starts the deterministic successor labeled by `label`: `label(builder)` builds its transition in place (a builder of
/// `repository`'s pool where it holds none), nothing written yet (the transition does not happen unless its outcome is).
template<TaskKind Kind, typename Label>
void start_successor(DeterministicOutcome<Kind>& out, const StateRepository<Kind>& repository, const Label& label)
{
    label(urd::builder_of(out.successor->label, repository.builders()));
    out.written = false;
}

/// Writes into `out` the single outcome of the set of distributions `set` (one distribution of one joint outcome: a
/// task the deterministic environment fits, require), filled by `make(picks, out)`, which returns whether it is valid.
/// Nothing is written if `fires(picks)` says the effects conflict, or if the outcome fails. Another shape is a task the
/// deterministic environment does not fit: std::logic_error.
template<TaskKind Kind, typename Label, typename Pick, typename Fires, typename Make>
void write_successor(DeterministicOutcome<Kind>& out,
                     const StateRepository<Kind>& repository,
                     const Label& label,
                     const OutcomeDistributions<Pick>& distributions,
                     OutcomeRange set,
                     Fires fires,
                     Make make)
{
    start_successor(out, repository, label);
    const auto alternatives = distributions.distributions(set);
    if (alternatives.size() != 1 || distributions.joints(alternatives.front()).size() != 1)
        throw std::logic_error("successors: nature picks an outcome, which the deterministic environment does not model.");
    const auto& joint = distributions.joints(alternatives.front()).front();
    if (!fires(distributions.picks(joint)))
        return;
    out.written = make(distributions.picks(joint), out);
}

/// Fills a deterministic successor's node with `apply(builder) -> Applied`, written into its state builder (its
/// changes to its parent with it), what its plan accumulated and its metric: build_outcome of the deterministic environment,
/// whose successor holds its state builder. Returns whether the happening fits the
/// state's temporal network.
template<TaskKind Kind, typename Apply>
bool build_outcome(const StateRepository<Kind>& repository, DeterministicOutcome<Kind>& out, Apply apply)
{
    auto& node = urd::built(out.successor->node);
    auto& state = urd::built(node.state);
    const auto applied = apply(state);
    node.metric = evaluate_metric(StateContext<Kind>(repository, state, applied.accumulators));
    node.total_cost = applied.accumulators.total_cost;
    node.total_time = applied.accumulators.total_time;
    return applied.scheduled;
}

/// `f(durative_action)` of the durative action an open action's binding names.
template<typename Result, formalism::DurativeActionRecordView V, typename F>
Result call_running(V durative_action, F& f)
{ return f(durative_action); }

/// An open action's binding naming an instantaneous action: std::logic_error.
template<typename Result, formalism::InstantaneousActionRecordView V, typename F>
Result call_running(V /*action*/, F& /*f*/)
{ throw std::logic_error("An open action whose binding names no durative action."); }

/// Calls `f(durative_action)` with the durative action an open action's binding names (its ActionVariant `action`):
/// std::logic_error where it names an action.
template<TaskKind Kind, typename F>
auto with_running_durative_action(formalism::ActionVariantView<Kind> action, F f)
{
    // Of the same type for every durative action (f reads what every environment's has).
    using Result = std::invoke_result_t<F&, formalism::DurativeActionView<Kind, DeterministicTag>>;
    return std::visit([&](auto concrete) { return call_running<Result>(concrete, f); }, action.variant());
}

}

#endif
