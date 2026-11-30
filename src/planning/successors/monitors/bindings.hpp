// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_SUCCESSORS_MONITORS_BINDINGS_HPP_
#define TYR_SRC_PLANNING_SUCCESSORS_MONITORS_BINDINGS_HPP_

#include "progression.hpp"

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
Truth prefix_truth(const std::vector<bool>& forall, std::span<const Valued<Truth>> bindings, std::size_t level, Truth untracked, std::size_t objects)
{
    if (level == forall.size())
        return bindings.empty() ? untracked : bindings.front().value;
    const auto universal = forall[level];
    const auto combine = universal ? conjunction : disjunction;
    auto value = universal ? Truth::TRUE : Truth::FALSE;
    const auto groups = for_each_group(bindings,
                                       level,
                                       [&](std::span<const Valued<Truth>> group)
                                       { value = combine(value, prefix_truth(forall, group, level + 1, untracked, objects)); });
    if (groups < objects)
        value = combine(value, prefix_truth(forall, {}, level + 1, untracked, objects));
    return value;
}

/// How many bindings of the levels below `depth` (a preference's quantifiers) have a prefix value from `depth` on that is
/// false: a preference's violations. The objects without a tracked binding at a level count together.
ygg::float_t
violated_bindings(const std::vector<bool>& forall, std::span<const Valued<Truth>> bindings, std::size_t level, std::size_t depth, Truth untracked, std::size_t objects)
{
    if (level == depth)
        return prefix_truth(forall, bindings, level, untracked, objects) == Truth::FALSE ? 1 : 0;
    auto count = ygg::float_t { 0 };
    const auto groups = for_each_group(bindings,
                                       level,
                                       [&](std::span<const Valued<Truth>> group)
                                       { count += violated_bindings(forall, group, level + 1, depth, untracked, objects); });
    if (groups < objects)
        count += static_cast<ygg::float_t>(objects - groups) * violated_bindings(forall, {}, level + 1, depth, untracked, objects);
    return count;
}

/// The values of the state formulas in a state (closed under the axioms): a derived atom grounded in a binding of its
/// monitor's quantifiers (formalism::try_ground) and looked up among the state's derived atoms.
template<TaskKind Kind>
class Leaves
{
public:
    Leaves(const StateContext<Kind>& state, const Shared& shared, MonitorProgram::Impl& impl) : m_state(&state), m_shared(&shared), m_impl(&impl) {}

    bool holds(f::AtomView<LiftedTag, f::DerivedTag> atom, std::span<const std::uint32_t> binding) const
    {
        auto grounding = m_impl->buffers.draw<urd::flat_vector<urd::index<f::Object>>>();
        for (const auto object : binding)
            grounding->push_back(urd::index<f::Object>(object));
        auto context = f::GroundingContext<f::Builder, f::Repository>(m_impl->builders, *m_shared->task, *grounding);
        const auto ground = f::try_ground(atom, context);
        return ground.has_value() && m_state->atom_storage().test(ground->index());
    }

    /// A state formula's value in a binding.
    LeafValue of(std::span<const std::uint32_t> binding) const
    {
        return LeafValue { [](const void* leaves, f::AtomView<LiftedTag, f::DerivedTag> atom, std::span<const std::uint32_t> values)
                           { return static_cast<const Leaves*>(leaves)->holds(atom, values); },
                           this,
                           binding };
    }

    /// Appends to `bindings` each binding of a monitor's quantifiers some state formula of which holds in the state (its
    /// candidates matched against the state's derived atoms): the others step as the monitor's default does.
    void candidates(const Monitor& monitor, List& bindings) const
    {
        auto partial = m_impl->buffers.draw<List>();
        for (const auto index : m_state->atom_storage().atoms())
        {
            const auto atom = m_shared->task->view(index);
            const auto predicate = static_cast<std::uint32_t>(atom.predicate().index().value);
            const auto objects = atom.row().template get<urd::index<f::Object>>();
            for (const auto& candidate : monitor.candidates)
            {
                if (candidate.predicate != predicate)
                    continue;
                partial->assign(monitor.forall.size(), no_slot);
                auto consistent = true;
                for (std::size_t i = 0; i < candidate.slots.size() && consistent; ++i)
                {
                    const auto slot = candidate.slots[i];
                    const auto object = static_cast<std::uint32_t>(objects[i].value);
                    consistent = slot == no_slot || (*partial)[slot] == no_slot || (*partial)[slot] == object;
                    if (slot != no_slot)
                        (*partial)[slot] = object;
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
            partial[slot] = object;
            expand(slot + 1, partial, bindings);
        }
        partial[slot] = no_slot;
    }

    const StateContext<Kind>* m_state;
    const Shared* m_shared;
    MonitorProgram::Impl* m_impl;
};

/// The value of each binding of a monitor (number `index` of `parts`; a precondition preference has none there) that it
/// evaluates on its own by `evaluate(step, term)`, by binding, into `values`: its tracked bindings (their formulas) and
/// its candidates (the default's), each once; returns its default's value (each other binding's, no state formula
/// holding; its one binding's for a monitor without quantifiers). The terms' anchors are `anchors`'.
template<typename Value, TaskKind Kind, typename Evaluate>
Value evaluate_monitor(const Leaves<Kind>& leaves,
                       const MonitorsBuilder& parts,
                       std::uint32_t index,
                       const Monitor& monitor,
                       const Shared& shared,
                       MonitorProgram::Impl& impl,
                       Clock& clock,
                       List& anchors,
                       Evaluate evaluate,
                       std::vector<Valued<Value>>& values)
{
    auto bindings = impl.buffers.draw<List>();
    auto terms = impl.buffers.draw<std::vector<Term>>();
    auto order = impl.buffers.draw<List>();
    auto reader = Step(shared, impl, clock, anchors, 0, LeafValue {});
    auto fallback = reader.term(monitor.initial, monitor.anchors);
    const auto stored = [&](const MonitorEntry& entry)
    { return reader.term(entry.formula, std::span<const std::uint32_t>(parts.anchors).subspan(entry.anchors_first, entry.anchors_count)); };
    for (const auto& entry : parts.entries)
    {
        if (entry.monitor != MonitorPosition(index))
            continue;
        if (entry.tracked == 0)
        {
            fallback = stored(entry);
            continue;
        }
        for (const auto& object : std::span(parts.objects).subspan(entry.first, entry.count))
            bindings->push_back(std::get<urd::index<formalism::Object>>(object).value);
        terms->push_back(stored(entry));
    }
    values.clear();
    const auto width = static_cast<std::uint32_t>(monitor.forall.size());
    if (width == 0)
    {
        auto step = Step(shared, impl, clock, anchors, 0, leaves.of({}));
        return evaluate(step, fallback);
    }
    const auto tracked = terms->size();
    leaves.candidates(monitor, *bindings);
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
    for (const auto i : *order)
    {
        auto step = Step(shared, impl, clock, anchors, width, leaves.of(binding(i)));
        values.push_back(Valued<Value> { binding(i), evaluate(step, (*terms)[i]) });
    }
    auto rest = Step(shared, impl, clock, anchors, width, LeafValue {});
    return evaluate(rest, fallback);
}

/// Calls `visit(index, monitor, values, fallback) -> bool` for each monitor of `state` (evaluate_monitor; the terms'
/// anchors `anchors'`, valid until the next monitor): whether none returned false.
template<typename Value, TaskKind Kind, typename Evaluate, typename Visit>
bool for_each_monitor(const StateContext<Kind>& state, const Shared& shared, MonitorProgram::Impl& impl, Clock& clock, List& anchors, Evaluate evaluate, Visit visit)
{
    const auto leaves = Leaves<Kind>(state, shared, impl);
    auto values = impl.buffers.draw<std::vector<Valued<Value>>>();
    for (std::uint32_t index = 0; index < shared.monitors.size(); ++index)
    {
        anchors.clear();
        const auto& monitor = shared.monitors[index];
        const auto fallback = evaluate_monitor<Value>(leaves, urd::record(state.monitors()), index, monitor, shared, impl, clock, anchors, evaluate, *values);
        if (!visit(index, monitor, std::span<const Valued<Value>>(*values), fallback))
            return false;
    }
    return true;
}

/// The value of a monitor's quantifier prefix (prefix_truth).
Truth prefix_value(const Shared& shared, const Monitor& monitor, std::span<const Valued<Truth>> values, Truth fallback)
{ return prefix_truth(monitor.forall, values, 0, fallback, shared.objects.size()); }

}

}

#endif
