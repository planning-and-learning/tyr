// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/monitor_program.hpp"

#include "monitors/program_monitors.hpp"

#include <memory>
#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace tyr::planning
{

template<TaskKind Kind>
MonitorProgram<Kind>::MonitorProgram(const Task<Kind>& task) : m_impl(std::make_unique<Impl>())
{
    auto shared = std::make_shared<Shared<Kind>>();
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
        shared->objects.push_back(constant.index());
    for (const auto object : view.objects())
        shared->objects.push_back(object.index());
    auto position = std::uint32_t { 0 };
    for (const auto preference : view.preferences())
        shared->preference_positions.emplace(preference.index(), position++);
    // The constants: the empty conjunction and disjunction.
    auto clock = Clock {};
    auto anchors = Anchors();
    auto step = Step<Kind>(*shared, *m_impl, clock, anchors, 0, LeafValue<Kind> {});
    shared->top = step.template junction<false>({}).formula;
    shared->bottom = step.template junction<true>({}).formula;
    for (const auto record : f::monitor::compile_monitors<Kind>(view, *shared->formulas))
        shared->monitors.push_back(program_monitor(*shared, record));
    m_impl->shared = std::move(shared);
}

template<TaskKind Kind>
MonitorProgram<Kind>::MonitorProgram(std::unique_ptr<Impl> impl) : m_impl(std::move(impl))
{
}

template<TaskKind Kind>
MonitorProgram<Kind>::~MonitorProgram() = default;

template<TaskKind Kind>
std::unique_ptr<MonitorProgram<Kind>> MonitorProgram<Kind>::make_worker() const
{
    auto impl = std::make_unique<Impl>();
    impl->shared = m_impl->shared;
    return std::unique_ptr<MonitorProgram>(new MonitorProgram(std::move(impl)));
}

template<TaskKind Kind>
bool MonitorProgram<Kind>::empty() const noexcept
{ return m_impl->shared->monitors.empty() && !m_impl->shared->precondition_preferences; }

template<TaskKind Kind>
bool MonitorProgram<Kind>::has_monitors() const noexcept
{ return !m_impl->shared->monitors.empty(); }

template<TaskKind Kind>
std::size_t MonitorProgram<Kind>::size() const noexcept
{ return m_impl->shared->monitors.size(); }

template<TaskKind Kind>
std::string MonitorProgram<Kind>::formula(const formalism::Constraint<Kind>& formula) const
{ return visit([&](const auto& index) { return fmt::format("{}", m_impl->shared->formulas->view(index)); }, formula); }

template<TaskKind Kind>
bool step_monitors(const StateContext<Kind>& parent, MonitorsBuilder<Kind>& successor, const MonitorProgram<Kind>& program, MonitorTime time)
{
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    if (shared.monitors.empty())
        return true;
    const auto lock = std::lock_guard(impl.lock);
    auto timepoints = impl.buffers.template draw<Timepoints>();
    auto anchors = impl.buffers.template draw<Anchors>();
    auto clock = clock_of(shared.temporal, *timepoints, time.parts, time.parts != nullptr ? &time.parts->network : nullptr, time.cases);
    // The successor's entries rewritten in place (their lists' capacity kept), the surplus dropped at the end.
    auto written = std::size_t { 0 };
    auto dead = false;
    auto truths = impl.buffers.template draw<std::vector<Valued<Truth>>>();
    const auto of = [&](const Term<Kind>& term) { return std::span<const Anchor>(*anchors).subspan(term.first, term.count); };
    const auto same = [&](const Term<Kind>& lhs, const Term<Kind>& rhs) { return lhs.formula == rhs.formula && std::ranges::equal(of(lhs), of(rhs)); };
    const auto write = [&](const Monitor<Kind>& monitor, std::uint32_t tracked, const Term<Kind>& term, std::span<const std::uint32_t> binding)
    {
        if (written == successor.entries.size())
            successor.entries.emplace_back();
        auto& entry = successor.entries[written++];
        entry.monitor = monitor.record.index();
        entry.tracked = tracked;
        entry.formula = term.formula;
        entry.anchors.clear();
        for (const auto anchor : of(term))
            entry.anchors.push_back(anchor);
        entry.binding.clear();
        for (const auto object : binding)
            entry.binding.push_back(urd::index<formalism::Object>(object));
    };
    for_each_monitor<Term<Kind>>(
        parent,
        shared,
        impl,
        clock,
        *anchors,
        [](Step<Kind>& step, const Term<Kind>& term) { return step.advance(term).now; },
        [&](const Monitor<Kind>& monitor, std::span<const Valued<Term<Kind>>> values, const Term<Kind>& fallback)
        {
            if (fallback.formula != monitor.initial || !std::ranges::equal(of(fallback), monitor.anchors))
                write(monitor, 0, fallback, {});
            truths->clear();
            for (const auto& [binding, term] : values)
            {
                if (same(term, fallback))
                    continue;
                write(monitor, 1, term, binding);
                truths->push_back(Valued<Truth> { binding, truth_of(shared, term.formula) });
            }
            dead = dead || (!monitor.soft() && prefix_value(shared, monitor, *truths, truth_of(shared, fallback.formula)) == Truth::FALSE);
            return true;
        });
    successor.entries.erase(successor.entries.begin() + static_cast<std::ptrdiff_t>(written), successor.entries.end());
    if (clock.temporal)
        settle_anchors<Kind>(impl, *timepoints, successor, *time.parts);
    return !dead && !clock.failed;
}

template<TaskKind Kind>
void count_preference_violations(const StateContext<Kind>& state,
                                 formalism::ConstraintListView<Kind> preferences,
                                 std::span<const urd::index<formalism::Object>> binding,
                                 MonitorsBuilder<Kind>& successor,
                                 const MonitorProgram<Kind>& program)
{
    if (preferences.empty())
        return;
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    const auto lock = std::lock_guard(impl.lock);
    const auto leaves = Leaves<Kind>(state, shared, impl);
    auto timepoints = impl.buffers.template draw<Timepoints>();
    auto anchors = impl.buffers.template draw<Anchors>();
    auto clock = clock_of(shared.temporal, *timepoints, nullptr, nullptr, nullptr);
    auto none = impl.buffers.template draw<MonitorsBuilder<Kind>>();
    auto values = impl.buffers.template draw<std::vector<Valued<Truth>>>();
    // A precondition preference ((forall (vars) (preference name formula))) over the action's parameters (bound to its
    // objects; a ground action's ground already) as monitors of the state: a violation per binding of its variables where
    // its formula is false.
    auto constraints = impl.buffers.template draw<std::vector<f::ConstraintView<Kind>>>();
    for (const auto preference : preferences)
    {
        if constexpr (std::same_as<Kind, LiftedTag>)
            constraints->push_back(urd::resolve(f::substitute(preference, 0, binding, impl.builders, *shared.formulas), *shared.formulas));
        else
            constraints->push_back(preference);
    }
    auto& counts = successor.counts;
    for (const auto record : f::monitor::compile_monitors<Kind>(*constraints, shared.objects, impl.builders, *shared.formulas))
    {
        const auto monitor = program_monitor(shared, record);
        if (!monitor.soft())
            continue;
        anchors->clear();
        const auto fallback = evaluate_monitor<Truth>(leaves, *none, monitor, shared, impl, clock, *anchors, ends_holding<Kind>, *values);
        const auto violations = violations_of(shared, monitor, *values, fallback);
        if (violations == 0)
            continue;
        const auto preference = record.preference()->index();
        const auto found = std::ranges::find(counts, preference, &PreferenceCount::preference);
        if (found != counts.end())
            found->count += static_cast<std::uint32_t>(violations);
        else
        {
            counts.push_back(PreferenceCount { preference, static_cast<std::uint32_t>(violations) });
            std::ranges::sort(counts, {}, &PreferenceCount::preference);
        }
    }
}

template<TaskKind Kind>
bool monitors_viable(const StateContext<Kind>& state, const MonitorProgram<Kind>& program)
{
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    // With durative actions the next happening may be at the state's time: the state is then no state of the trajectory
    // (PDDL 3 reads one state per time), and its formulas stay as they are, none false (or it would not have been made).
    if (shared.monitors.empty() || shared.temporal)
        return true;
    const auto lock = std::lock_guard(impl.lock);
    auto anchors = impl.buffers.template draw<Anchors>();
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
                                      [&](Step<Kind>& step, const Term<Kind>& term)
                                      { return step.ends(term) || step.advance(term).now.formula != shared.bottom ? Truth::UNKNOWN : Truth::FALSE; },
                                      [&](const Monitor<Kind>& monitor, std::span<const Valued<Truth>> values, Truth fallback)
                                      { return monitor.soft() || prefix_value(shared, monitor, values, fallback) != Truth::FALSE; });
                              });
}

template<TaskKind Kind>
bool monitors_accept(const StateContext<Kind>& state, const MonitorProgram<Kind>& program)
{
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    if (shared.monitors.empty())
        return true;
    const auto lock = std::lock_guard(impl.lock);
    auto anchors = impl.buffers.template draw<Anchors>();
    return for_each_time_case(shared,
                              impl,
                              urd::record(state.timeline()),
                              [&](Clock& clock)
                              {
                                  return for_each_monitor<Truth>(state,
                                                                 shared,
                                                                 impl,
                                                                 clock,
                                                                 *anchors,
                                                                 ends_holding<Kind>,
                                                                 [&](const Monitor<Kind>& monitor, std::span<const Valued<Truth>> values, Truth fallback)
                                                                 { return monitor.soft() || prefix_value(shared, monitor, values, fallback) == Truth::TRUE; });
                              });
}

template<TaskKind Kind>
std::vector<ygg::float_t> preference_violations(const StateContext<Kind>& state, const MonitorProgram<Kind>& program)
{
    auto& impl = program.impl();
    const auto& shared = *impl.shared;
    auto result = std::vector<ygg::float_t>(shared.preference_positions.size(), 0);
    for (const auto& count : urd::record(state.monitors()).counts)
        result.at(shared.preference_positions.at(count.preference)) += static_cast<ygg::float_t>(count.count);
    if (shared.monitors.empty())
        return result;
    // The fewest violations over the schedules (each case of the time conditions read): the plan's schedule is chosen.
    const auto lock = std::lock_guard(impl.lock);
    auto anchors = impl.buffers.template draw<Anchors>();
    auto best = std::optional<std::vector<ygg::float_t>>();
    auto current = std::vector<ygg::float_t>();
    const auto sum = [](const std::vector<ygg::float_t>& values) { return std::accumulate(values.begin(), values.end(), ygg::float_t { 0 }); };
    for_each_time_case(shared,
                       impl,
                       urd::record(state.timeline()),
                       [&](Clock& clock)
                       {
                           current = result;
                           for_each_monitor<Truth>(state,
                                                   shared,
                                                   impl,
                                                   clock,
                                                   *anchors,
                                                   ends_holding<Kind>,
                                                   [&](const Monitor<Kind>& monitor, std::span<const Valued<Truth>> values, Truth fallback)
                                                   {
                                                       if (monitor.soft())
                                                           current.at(shared.preference_positions.at(monitor.record.preference()->index())) +=
                                                               violations_of(shared, monitor, values, fallback);
                                                       return true;
                                                   });
                           if (!clock.failed && (!best.has_value() || sum(current) < sum(*best)))
                               best = current;
                           return false;
                       });
    return best.has_value() ? *best : result;
}

template class MonitorProgram<GroundTag>;
template class MonitorProgram<LiftedTag>;
template bool step_monitors(const StateContext<GroundTag>&, MonitorsBuilder<GroundTag>&, const MonitorProgram<GroundTag>&, MonitorTime);
template bool step_monitors(const StateContext<LiftedTag>&, MonitorsBuilder<LiftedTag>&, const MonitorProgram<LiftedTag>&, MonitorTime);
template void count_preference_violations(const StateContext<GroundTag>&,
                                          formalism::ConstraintListView<GroundTag>,
                                          std::span<const urd::index<formalism::Object>>,
                                          MonitorsBuilder<GroundTag>&,
                                          const MonitorProgram<GroundTag>&);
template void count_preference_violations(const StateContext<LiftedTag>&,
                                          formalism::ConstraintListView<LiftedTag>,
                                          std::span<const urd::index<formalism::Object>>,
                                          MonitorsBuilder<LiftedTag>&,
                                          const MonitorProgram<LiftedTag>&);
template bool monitors_viable(const StateContext<GroundTag>&, const MonitorProgram<GroundTag>&);
template bool monitors_viable(const StateContext<LiftedTag>&, const MonitorProgram<LiftedTag>&);
template bool monitors_accept(const StateContext<GroundTag>&, const MonitorProgram<GroundTag>&);
template bool monitors_accept(const StateContext<LiftedTag>&, const MonitorProgram<LiftedTag>&);
template std::vector<ygg::float_t> preference_violations(const StateContext<GroundTag>&, const MonitorProgram<GroundTag>&);
template std::vector<ygg::float_t> preference_violations(const StateContext<LiftedTag>&, const MonitorProgram<LiftedTag>&);
}
