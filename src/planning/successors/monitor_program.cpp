// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/monitor_program.hpp"

#include "monitors/compile.hpp"

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace tyr::planning
{

template<TaskKind Kind>
MonitorProgram::MonitorProgram(const Task<Kind>& task) : m_impl(std::make_unique<Impl>())
{
    auto shared = std::make_shared<Shared>();
    shared->task = task.repository();
    shared->formulas = std::make_shared<f::Repository>(shared->task.get());
    const auto view = task.task();
    const auto domain = view.domain();
    shared->temporal = !view.timed_literals().empty() || f::has_durative_actions(domain);
    f::for_each_action(domain, [&](auto action) { shared->precondition_preferences = shared->precondition_preferences || !action.preferences().empty(); });
    f::for_each_durative_action(domain,
                                [&](auto durative_action)
                                {
                                    shared->precondition_preferences = shared->precondition_preferences || !durative_action.start().preferences().empty()
                                                                       || !durative_action.end_preferences().empty();
                                });
    for (const auto constant : domain.constants())
        shared->objects.push_back(static_cast<std::uint32_t>(constant.index().value));
    for (const auto object : view.objects())
        shared->objects.push_back(static_cast<std::uint32_t>(object.index().value));
    auto position = std::uint32_t { 0 };
    for (const auto preference : view.preferences())
        shared->preference_positions.emplace(std::string(preference.name()), position++);
    // The constants: the empty conjunction and disjunction.
    auto clock = Clock {};
    auto anchors = Anchors();
    auto step = Step(*shared, *m_impl, clock, anchors, 0, LeafValue {});
    shared->top = step.junction<false>({}).formula;
    shared->bottom = step.junction<true>({}).formula;
    for (const auto constraint : domain.constraints())
        add_monitors(*shared, step, constraint, {}, std::nullopt, 0, shared->monitors);
    for (const auto constraint : view.constraints())
        add_monitors(*shared, step, constraint, {}, std::nullopt, 0, shared->monitors);
    m_impl->shared = std::move(shared);
}

MonitorProgram::MonitorProgram(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

MonitorProgram::~MonitorProgram() = default;

std::unique_ptr<MonitorProgram> MonitorProgram::make_worker() const
{
    auto impl = std::make_unique<Impl>();
    impl->shared = m_impl->shared;
    return std::unique_ptr<MonitorProgram>(new MonitorProgram(std::move(impl)));
}

bool MonitorProgram::empty() const noexcept { return m_impl->shared->monitors.empty() && !m_impl->shared->precondition_preferences; }

bool MonitorProgram::has_monitors() const noexcept { return !m_impl->shared->monitors.empty(); }


std::size_t MonitorProgram::size() const noexcept { return m_impl->shared->monitors.size(); }

std::string MonitorProgram::formula(const formalism::Constraint& formula) const
{ return visit([&](const auto& index) { return fmt::format("{}", m_impl->shared->formulas->view(index)); }, formula); }

template<TaskKind Kind>
bool step_monitors(const StateContext<Kind>& parent, MonitorsBuilder& successor, const MonitorProgram& program, MonitorTime time)
{
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    if (shared.monitors.empty())
        return true;
    const auto lock = std::lock_guard(impl.lock);
    auto timepoints = impl.buffers.draw<Timepoints>();
    auto anchors = impl.buffers.draw<Anchors>();
    auto clock = clock_of(shared, *timepoints, time.parts, time.parts != nullptr ? &time.parts->network : nullptr, time.cases);
    successor.entries.clear();
    successor.objects.clear();
    successor.anchors.clear();
    auto dead = false;
    auto truths = impl.buffers.draw<std::vector<Valued<Truth>>>();
    const auto of = [&](const Term& term) { return std::span<const Anchor>(*anchors).subspan(term.first, term.count); };
    const auto same = [&](const Term& lhs, const Term& rhs) { return lhs.formula == rhs.formula && std::ranges::equal(of(lhs), of(rhs)); };
    const auto write = [&](std::uint32_t index, std::uint32_t tracked, const Term& term, std::span<const std::uint32_t> binding)
    {
        successor.entries.push_back(MonitorEntry { MonitorPosition(index),
                                                   tracked,
                                                   term.formula,
                                                   static_cast<std::uint32_t>(successor.anchors.size()),
                                                   term.count,
                                                   static_cast<std::uint32_t>(successor.objects.size()),
                                                   static_cast<std::uint32_t>(binding.size()) });
        successor.anchors.insert(successor.anchors.end(), of(term).begin(), of(term).end());
        for (const auto object : binding)
            successor.objects.push_back(urd::index<formalism::Object>(object));
    };
    for_each_monitor<Term>(
        parent,
        shared,
        impl,
        clock,
        *anchors,
        [](Step& step, const Term& term) { return step.advance(term).now; },
        [&](std::uint32_t index, const Monitor& monitor, std::span<const Valued<Term>> values, const Term& fallback)
        {
            if (fallback.formula != monitor.initial || !std::ranges::equal(of(fallback), monitor.anchors))
                write(index, 0, fallback, {});
            truths->clear();
            for (const auto& [binding, term] : values)
            {
                if (same(term, fallback))
                    continue;
                write(index, 1, term, binding);
                truths->push_back(Valued<Truth> { binding, truth_of(shared, term.formula) });
            }
            dead = dead || (!monitor.preference.has_value() && prefix_value(shared, monitor, *truths, truth_of(shared, fallback.formula)) == Truth::FALSE);
            return true;
        });
    if (clock.temporal)
        settle_anchors(impl, *timepoints, successor, *time.parts);
    return !dead && !clock.failed;
}

template<TaskKind Kind>
void count_preference_violations(const StateContext<Kind>& state,
                                 formalism::ConstraintListView preferences,
                                 std::span<const std::uint32_t> objects,
                                 MonitorsBuilder& successor,
                                 const MonitorProgram& program)
{
    if (preferences.empty())
        return;
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    const auto lock = std::lock_guard(impl.lock);
    const auto leaves = Leaves<Kind>(state, shared, impl);
    auto timepoints = impl.buffers.draw<Timepoints>();
    auto anchors = impl.buffers.draw<Anchors>();
    auto clock = clock_of(shared, *timepoints, nullptr, nullptr, nullptr);
    auto none = impl.buffers.draw<MonitorsBuilder>();
    auto monitors = impl.buffers.draw<std::vector<Monitor>>();
    auto values = impl.buffers.draw<std::vector<Valued<Truth>>>();
    // A precondition preference ((forall (vars) (preference name formula))) over the action's parameters (bound to its
    // objects) as a monitor of the state: a violation per binding of its variables where its formula is false.
    auto step = Step(shared, impl, clock, *anchors, 0, LeafValue {});
    for (const auto preference : preferences)
    {
        monitors->clear();
        add_monitors(shared, step, step.view(step.substitute(preference, 0, objects)), {}, std::nullopt, 0, *monitors);
        for (const auto& monitor : *monitors)
        {
            anchors->clear();
            const auto fallback = evaluate_monitor<Truth>(leaves, *none, no_slot, monitor, shared, impl, clock, *anchors, ends_holding, *values);
            const auto violations = static_cast<ygg::float_t>(monitor.multiplicity) * violated_bindings(monitor.forall, *values, 0, monitor.depth, fallback, shared.objects.size());
            if (violations == 0 || !monitor.preference.has_value())
                continue;
            auto& counts = successor.counts;
            const auto found = std::ranges::find(counts, PreferencePosition(*monitor.preference), &PreferenceCount::preference);
            if (found != counts.end())
                found->count += static_cast<std::uint32_t>(violations);
            else
            {
                counts.push_back(PreferenceCount { PreferencePosition(*monitor.preference), static_cast<std::uint32_t>(violations) });
                std::ranges::sort(counts, {}, &PreferenceCount::preference);
            }
        }
    }
}

template<TaskKind Kind>
bool monitors_viable(const StateContext<Kind>& state, const MonitorProgram& program)
{
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    // With durative actions the next happening may be at the state's time: the state is then no state of the trajectory
    // (PDDL 3 reads one state per time), and its formulas stay as they are, none false (or it would not have been made).
    if (shared.monitors.empty() || shared.temporal)
        return true;
    const auto lock = std::lock_guard(impl.lock);
    auto anchors = impl.buffers.draw<Anchors>();
    return for_each_time_case(shared,
                              impl,
                              urd::record(state.timeline()),
                              [&](Clock& clock)
                              {
                                  return for_each_monitor<Truth>(
                                      state,
                                      shared,
                                      impl,
                                      clock,
                                      *anchors,
                                      [&](Step& step, const Term& term)
                                      { return step.ends(term) || step.advance(term).now.formula != shared.bottom ? Truth::UNKNOWN : Truth::FALSE; },
                                      [&](std::uint32_t /*index*/, const Monitor& monitor, std::span<const Valued<Truth>> values, Truth fallback)
                                      { return monitor.preference.has_value() || prefix_value(shared, monitor, values, fallback) != Truth::FALSE; });
                              });
}

template<TaskKind Kind>
bool monitors_accept(const StateContext<Kind>& state, const MonitorProgram& program)
{
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    if (shared.monitors.empty())
        return true;
    const auto lock = std::lock_guard(impl.lock);
    auto anchors = impl.buffers.draw<Anchors>();
    return for_each_time_case(shared,
                              impl,
                              urd::record(state.timeline()),
                              [&](Clock& clock)
                              {
                                  return for_each_monitor<Truth>(
                                      state,
                                      shared,
                                      impl,
                                      clock,
                                      *anchors,
                                      ends_holding,
                                      [&](std::uint32_t /*index*/, const Monitor& monitor, std::span<const Valued<Truth>> values, Truth fallback)
                                      { return monitor.preference.has_value() || prefix_value(shared, monitor, values, fallback) == Truth::TRUE; });
                              });
}

template<TaskKind Kind>
std::vector<ygg::float_t> preference_violations(const StateContext<Kind>& state, const MonitorProgram& program)
{
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    auto result = std::vector<ygg::float_t>(state.task().task().preferences().size(), 0);
    for (const auto& count : urd::record(state.monitors()).counts)
        result.at(count.preference.value) += static_cast<ygg::float_t>(count.count);
    if (shared.monitors.empty())
        return result;
    // The fewest violations over the schedules (each case of the time conditions read): the plan's schedule is chosen.
    const auto lock = std::lock_guard(impl.lock);
    auto anchors = impl.buffers.draw<Anchors>();
    auto best = std::optional<std::vector<ygg::float_t>>();
    auto current = std::vector<ygg::float_t>();
    const auto sum = [](const std::vector<ygg::float_t>& values) { return std::accumulate(values.begin(), values.end(), ygg::float_t { 0 }); };
    for_each_time_case(shared,
                       impl,
                       urd::record(state.timeline()),
                       [&](Clock& clock)
                       {
                           current = result;
                           for_each_monitor<Truth>(
                               state,
                               shared,
                               impl,
                               clock,
                               *anchors,
                               ends_holding,
                               [&](std::uint32_t /*index*/, const Monitor& monitor, std::span<const Valued<Truth>> values, Truth fallback)
                               {
                                   if (monitor.preference.has_value())
                                       current.at(*monitor.preference) +=
                                           static_cast<ygg::float_t>(monitor.multiplicity) * violated_bindings(monitor.forall, values, 0, monitor.depth, fallback, shared.objects.size());
                                   return true;
                               });
                           if (!clock.failed && (!best.has_value() || sum(current) < sum(*best)))
                               best = current;
                           return false;
                       });
    return best.has_value() ? *best : result;
}

template MonitorProgram::MonitorProgram(const Task<GroundTag>& task);
template MonitorProgram::MonitorProgram(const Task<LiftedTag>& task);
template bool step_monitors(const StateContext<GroundTag>&, MonitorsBuilder&, const MonitorProgram&, MonitorTime);
template bool step_monitors(const StateContext<LiftedTag>&, MonitorsBuilder&, const MonitorProgram&, MonitorTime);
template void
count_preference_violations(const StateContext<GroundTag>&, formalism::ConstraintListView, std::span<const std::uint32_t>, MonitorsBuilder&, const MonitorProgram&);
template void
count_preference_violations(const StateContext<LiftedTag>&, formalism::ConstraintListView, std::span<const std::uint32_t>, MonitorsBuilder&, const MonitorProgram&);
template bool monitors_viable(const StateContext<GroundTag>&, const MonitorProgram&);
template bool monitors_viable(const StateContext<LiftedTag>&, const MonitorProgram&);
template bool monitors_accept(const StateContext<GroundTag>&, const MonitorProgram&);
template bool monitors_accept(const StateContext<LiftedTag>&, const MonitorProgram&);
template std::vector<ygg::float_t> preference_violations(const StateContext<GroundTag>&, const MonitorProgram&);
template std::vector<ygg::float_t> preference_violations(const StateContext<LiftedTag>&, const MonitorProgram&);
}
