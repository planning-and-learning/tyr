// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_MONITORS_BINDINGS_HPP_
#define TYR_SRC_PLANNING_MONITORS_BINDINGS_HPP_

#include "progression.hpp"

#include "tyr/datalog/fact_sets.hpp"
#include "tyr/datalog/lifted/contexts/program.hpp"
#include "tyr/datalog/solver.hpp"

// Quantified monitors: their tracked bindings, the state formulas' values (Leaves), the prefix's value.
// Private to monitor_program.cpp (one translation unit, its anonymous namespace).

namespace tyr::planning
{

namespace
{


/// Calls `visit(group)` for each group of `bindings` (sorted by binding) that bind the same object at `level`, in order:
/// how many groups (objects with a tracked binding there).
template<typename Visit>
std::size_t for_each_group(std::span<const Valued<Truth>> bindings, std::size_t level, const Visit& visit)
{
    auto groups = std::size_t { 0 };
    for (std::size_t first = 0; first < bindings.size();)
    {
        auto last = first + 1;
        while (last < bindings.size() && bindings[last].binding[level] == bindings[first].binding[level])
            ++last;
        visit(bindings.subspan(first, last - first));
        ++groups;
        first = last;
    }
    return groups;
}

// A monitor's quantifier prefix ranges over every object at every level. That is exact: a binding has no tracked value
// only where its state formulas' atoms are all false, and then its value is the one every untracked binding shares
// (`untracked`), whatever its objects' types; a binding to an object of another type whose type guard makes an atom true
// leaves that common formula and is tracked with its own value.

/// The value of a quantifier prefix from `level` on, over its tracked `bindings` (sorted, equal below `level`): at a
/// universal level the conjunction, at an existential one the disjunction, of each object's value there (a group's, or
/// `untracked` for the objects without a tracked binding).
Truth prefix_truth(std::span<const std::uint8_t> universal, std::span<const Valued<Truth>> bindings, std::size_t level, Truth untracked, std::size_t objects)
{
    if (level == universal.size())
        return bindings.empty() ? untracked : bindings.front().value;
    const auto all = universal[level] != 0;
    const auto combine = all ? conjunction : disjunction;
    auto value = all ? Truth::TRUE : Truth::FALSE;
    const auto groups = for_each_group(bindings,
                                       level,
                                       [&](std::span<const Valued<Truth>> group)
                                       { value = combine(value, prefix_truth(universal, group, level + 1, untracked, objects)); });
    if (groups < objects)
        value = combine(value, prefix_truth(universal, {}, level + 1, untracked, objects));
    return value;
}

/// How many bindings of the levels below `depth` (a preference's quantifiers) have a prefix value from `depth` on that is
/// false: a preference's violations. The objects without a tracked binding at a level count together.
ygg::float_t
violated_bindings(std::span<const std::uint8_t> universal, std::span<const Valued<Truth>> bindings, std::size_t level, std::size_t depth, Truth untracked, std::size_t objects)
{
    if (level == depth)
        return prefix_truth(universal, bindings, level, untracked, objects) == Truth::FALSE ? 1 : 0;
    auto count = ygg::float_t { 0 };
    const auto groups = for_each_group(bindings,
                                       level,
                                       [&](std::span<const Valued<Truth>> group)
                                       { count += violated_bindings(universal, group, level + 1, depth, untracked, objects); });
    if (groups < objects)
        count += static_cast<ygg::float_t>(objects - groups) * violated_bindings(universal, {}, level + 1, depth, untracked, objects);
    return count;
}

/// The values of the state formulas in a state (closed under the axioms): a condition decided in a binding of its
/// monitor's free variables and quantifiers (is_applicable, lifted; a ground one in the state), and the bindings for which
/// a lifted monitor's state formulas hold, its candidates (the state formula program's head atoms, the program run once
/// per state, as an action's applicable bindings are found).
template<TaskKind Kind>
class Leaves
{
public:
    Leaves(const StateContext<Kind>& state, const Shared<Kind>& shared, typename MonitorProgram<Kind>::Impl& impl) :
        m_state(&state),
        m_shared(&shared),
        m_impl(&impl)
    {
        if constexpr (std::same_as<Kind, LiftedTag>)
        {
            if (m_impl->workspace == nullptr)
                return;
            auto& workspace = *m_impl->workspace;
            workspace.reset_evaluation();
            insert_extended_state(state, *m_shared->repository, AllStateInputs {}, workspace);
            auto context = datalog::ProgramExecutionContext<LiftedTag>::from_reset_workspace(workspace);
            datalog::execute_model(context, *m_impl->execution_context);
        }
    }

    bool holds(f::ConjunctiveConditionView<Kind> condition, std::span<const std::uint32_t> binding) const
    {
        if constexpr (std::same_as<Kind, GroundTag>)
            return is_applicable(condition, *m_state);
        else
        {
            auto grounding = m_impl->buffers.template draw<urd::flat_vector<urd::index<f::Object>>>();
            for (const auto object : binding)
                grounding->push_back(urd::index<f::Object>(object));
            auto grounder = f::GroundingContext<f::Builder, f::Repository>(m_impl->builders, *m_shared->repository, *grounding);
            return is_applicable(condition, ApplicabilityContext { *m_state, grounder, *m_shared->fdr });
        }
    }

    /// A state formula's value in a binding.
    LeafValue<Kind> of(std::span<const std::uint32_t> binding) const
    {
        return LeafValue<Kind> { [](const void* leaves, f::ConjunctiveConditionView<Kind> condition, std::span<const std::uint32_t> values)
                                 { return static_cast<const Leaves*>(leaves)->holds(condition, values); },
                                 this,
                                 binding };
    }

    /// Appends to `bindings` each binding of a monitor's quantifiers (its prefix slots) some state formula of which holds
    /// in the state with its free variables bound to `fixed`: its candidates' head atoms that agree with `fixed`, their
    /// unread slots over all objects. The others step as the monitor's default does.
    void candidates(const Monitor<Kind>& monitor, std::span<const std::uint32_t> fixed, List& bindings) const
    {
        if constexpr (std::same_as<Kind, LiftedTag>)
        {
            auto partial = m_impl->buffers.template draw<List>();
            const auto free = monitor.free();
            const auto& facts = m_impl->workspace->facts.fact_sets.template get<f::DerivedTag>();
            for (const auto& candidate : monitor.candidates)
                for (const auto& row : datalog::rows(facts, candidate.predicate.value))
                {
                    partial->assign(monitor.slots(), no_slot);
                    auto consistent = true;
                    auto i = std::size_t { 0 };
                    for (const auto object : row.template get<urd::index<f::Object>>())
                    {
                        const auto position = candidate.positions[i++];
                        const auto value = static_cast<std::uint32_t>(object.value);
                        if (position < free)
                            consistent = consistent && fixed[position] == value;
                        else
                            (*partial)[position - free] = value;
                    }
                    if (consistent)
                        expand(0, *partial, bindings);
                }
        }
    }

private:
    /// Every binding the partial one extends (its unset slots over all objects), appended.
    void expand(std::size_t slot, List& partial, List& bindings) const
    {
        if (slot == partial.size())
        {
            bindings.insert(bindings.end(), partial.begin(), partial.end());
            return;
        }
        if (partial[slot] != no_slot)
        {
            expand(slot + 1, partial, bindings);
            return;
        }
        for (const auto object : m_shared->objects)
        {
            partial[slot] = static_cast<std::uint32_t>(object.value);
            expand(slot + 1, partial, bindings);
        }
        partial[slot] = no_slot;
    }

    const StateContext<Kind>* m_state;
    const Shared<Kind>* m_shared;
    typename MonitorProgram<Kind>::Impl* m_impl;
};

/// The value of each binding of a monitor (its entries among `parts`; a precondition preference has none there) that it
/// evaluates on its own by `evaluate(step, term)`, by binding, into `values`: its tracked bindings (their formulas) and
/// its candidates (the default's), each once; returns its default's value (each other binding's, no state formula
/// holding; its one binding's for a monitor without quantifiers). Its free variables are bound to `fixed` (an action's
/// binding for its precondition preferences): its state formulas read them before its prefix's. The terms' anchors are
/// `anchors`'.
template<typename Value, TaskKind Kind, typename Evaluate>
Value evaluate_monitor(const Leaves<Kind>& leaves,
                       const MonitorsBuilder<Kind>& parts,
                       const Monitor<Kind>& monitor,
                       std::span<const std::uint32_t> fixed,
                       const Shared<Kind>& shared,
                       typename MonitorProgram<Kind>::Impl& impl,
                       Clock& clock,
                       Anchors& anchors,
                       Evaluate evaluate,
                       std::vector<Valued<Value>>& values)
{
    auto bindings = impl.buffers.template draw<List>();
    auto terms = impl.buffers.template draw<std::vector<Term<Kind>>>();
    auto order = impl.buffers.template draw<List>();
    auto reader = Step<Kind>(shared, impl, clock, anchors, 0, LeafValue<Kind> {});
    auto fallback = reader.term(monitor.initial, monitor.anchors);
    const auto stored = [&](const MonitorEntry<Kind>& entry) { return reader.term(entry.formula, std::span<const Anchor>(entry.anchors)); };
    for (const auto& entry : parts.entries)
    {
        if (entry.monitor != monitor.record.index())
            continue;
        if (entry.tracked == 0)
        {
            fallback = stored(entry);
            continue;
        }
        for (const auto object : entry.binding)
            bindings->push_back(object.value);
        terms->push_back(stored(entry));
    }
    values.clear();
    const auto width = static_cast<std::uint32_t>(monitor.slots());
    const auto free = static_cast<std::uint32_t>(fixed.size());
    if (width == 0)
    {
        auto step = Step<Kind>(shared, impl, clock, anchors, free, leaves.of(fixed));
        return evaluate(step, fallback);
    }
    const auto tracked = terms->size();
    leaves.candidates(monitor, fixed, *bindings);
    terms->resize(bindings->size() / width, fallback);
    for (std::uint32_t i = 0; i < terms->size(); ++i)
        order->push_back(i);
    const auto binding = [&](std::uint32_t i) { return std::span<const std::uint32_t>(*bindings).subspan(static_cast<std::size_t>(i) * width, width); };
    // By binding, a tracked one before a candidate of its binding.
    std::ranges::sort(*order,
                      [&](std::uint32_t a, std::uint32_t b)
                      {
                          const auto left = binding(a);
                          const auto right = binding(b);
                          if (const auto comparison = std::lexicographical_compare_three_way(left.begin(), left.end(), right.begin(), right.end());
                              comparison != 0)
                              return comparison < 0;
                          return a < tracked && b >= tracked;
                      });
    order->erase(std::unique(order->begin(), order->end(), [&](std::uint32_t a, std::uint32_t b) { return std::ranges::equal(binding(a), binding(b)); }),
                 order->end());
    // A state formula reads the free variables' objects, then the binding's.
    auto leaf = impl.buffers.template draw<List>();
    for (const auto i : *order)
    {
        leaf->assign(fixed.begin(), fixed.end());
        leaf->insert(leaf->end(), binding(i).begin(), binding(i).end());
        auto step = Step<Kind>(shared, impl, clock, anchors, free + width, leaves.of(*leaf));
        values.push_back(Valued<Value> { binding(i), evaluate(step, (*terms)[i]) });
    }
    auto rest = Step<Kind>(shared, impl, clock, anchors, free + width, LeafValue<Kind> {});
    return evaluate(rest, fallback);
}

/// Calls `visit(monitor, values, fallback) -> bool` for each monitor of `state` (evaluate_monitor; the terms' anchors
/// `anchors'`, valid until the next monitor): whether none returned false.
template<typename Value, TaskKind Kind, typename Evaluate, typename Visit>
bool for_each_monitor(const StateContext<Kind>& state,
                      const Shared<Kind>& shared,
                      typename MonitorProgram<Kind>::Impl& impl,
                      Clock& clock,
                      Anchors& anchors,
                      Evaluate evaluate,
                      Visit visit)
{
    const auto leaves = Leaves<Kind>(state, shared, impl);
    auto values = impl.buffers.template draw<std::vector<Valued<Value>>>();
    for (const auto& monitor : shared.monitors)
    {
        anchors.clear();
        const auto fallback = evaluate_monitor<Value>(leaves, urd::record(state.monitors()), monitor, {}, shared, impl, clock, anchors, evaluate, *values);
        if (!visit(monitor, std::span<const Valued<Value>>(*values), fallback))
            return false;
    }
    return true;
}

/// The value of a monitor's quantifier prefix (prefix_truth).
template<TaskKind Kind>
Truth prefix_value(const Shared<Kind>& shared, const Monitor<Kind>& monitor, std::span<const Valued<Truth>> values, Truth fallback)
{ return prefix_truth(monitor.universal(), values, 0, fallback, shared.objects.size()); }

/// The violations of a soft monitor's preference: those of its bindings outside the preference whose prefix value is
/// false, each for as many occurrences as it stands for.
template<TaskKind Kind>
ygg::float_t violations_of(const Shared<Kind>& shared, const Monitor<Kind>& monitor, std::span<const Valued<Truth>> values, Truth fallback)
{
    return static_cast<ygg::float_t>(monitor.record.multiplicity())
           * violated_bindings(monitor.universal(), values, 0, monitor.record.depth(), fallback, shared.objects.size());
}

}

}

#endif
