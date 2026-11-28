/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SERIALIZED_EVENT_HANDLER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SERIALIZED_EVENT_HANDLER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/serialized/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"

#include <concepts>
#include <cstddef>
#include <memory>

namespace tyr::planning::serialized
{

template<TaskKind Kind, std::copy_constructible Stats = tyr::planning::Statistics>
class EventHandler
{
public:
    EventHandler() = default;
    virtual ~EventHandler() = default;

    virtual void on_start_search() = 0;
    virtual void on_start_subsearch(ygg::uint_t subsearch_index) = 0;
    virtual void add_subsearch_statistics(const tyr::planning::Statistics& search_statistics, const Stats& solver_statistics) = 0;
    virtual void on_end_subsearch(ygg::uint_t subsearch_index, tyr::planning::SearchStatus status) = 0;
    virtual void on_end_search(tyr::planning::SearchStatus status, const tyr::planning::Statistics& statistics) = 0;
    virtual void on_solved(const PlanBuilderView<DeterministicTag, Kind>& plan) = 0;

protected:
    EventHandler(const EventHandler&) = default;
    EventHandler& operator=(const EventHandler&) = default;
    EventHandler(EventHandler&&) = default;
    EventHandler& operator=(EventHandler&&) = default;
};

template<typename Derived, TaskKind Kind, std::copy_constructible Stats = tyr::planning::Statistics>
class EventHandlerBase : public EventHandler<Kind, Stats>
{
private:
    Statistics<Stats> m_statistics;
    size_t m_verbosity = 0;

private:
    EventHandlerBase() = default;
    friend Derived;

    [[nodiscard]] constexpr const auto& self() const { return static_cast<const Derived&>(*this); }

    constexpr auto& self() { return static_cast<Derived&>(*this); }

    [[nodiscard]] bool verbosity(size_t level) const { return m_verbosity >= level; }

public:
    explicit EventHandlerBase(size_t verbosity = 0) : m_statistics(), m_verbosity(verbosity) {}

    void on_start_search() override
    {
        m_statistics.clear();

        if (verbosity(1))
            self().on_start_search_impl();
    }

    void on_start_subsearch(ygg::uint_t subsearch_index) override
    {
        if (verbosity(1))
            self().on_start_subsearch_impl(subsearch_index);
    }

    void add_subsearch_statistics(const tyr::planning::Statistics& search_statistics, const Stats& solver_statistics) override
    {
        m_statistics.add_search_statistics(search_statistics);
        m_statistics.add_solver_statistics(solver_statistics);
    }

    void on_end_subsearch(ygg::uint_t subsearch_index, tyr::planning::SearchStatus status) override
    {
        if (verbosity(1))
            self().on_end_subsearch_impl(subsearch_index, status);
    }

    void on_end_search(tyr::planning::SearchStatus status, const tyr::planning::Statistics& statistics) override
    {
        if (verbosity(1))
            self().on_end_search_impl(status, statistics);
    }

    void on_solved(const PlanBuilderView<DeterministicTag, Kind>& plan) override
    {
        if (verbosity(1))
            self().on_solved_impl(plan);
    }

    [[nodiscard]] const Statistics<Stats>& get_statistics() const { return m_statistics; }
};

template<TaskKind Kind, std::copy_constructible Stats = tyr::planning::Statistics>
class DefaultEventHandler : public EventHandlerBase<DefaultEventHandler<Kind, Stats>, Kind, Stats>
{
private:
    friend class EventHandlerBase<DefaultEventHandler<Kind, Stats>, Kind, Stats>;

    void on_start_search_impl() const {}

    void on_start_subsearch_impl(ygg::uint_t subsearch_index) const { static_cast<void>(subsearch_index); }

    void on_end_subsearch_impl(ygg::uint_t subsearch_index, SearchStatus status) const
    {
        static_cast<void>(subsearch_index);
        static_cast<void>(status);
    }

    void on_end_search_impl(SearchStatus status, const tyr::planning::Statistics& statistics) const
    {
        static_cast<void>(status);
        static_cast<void>(statistics);
    }

    void on_solved_impl(const PlanBuilderView<DeterministicTag, Kind>& plan) const { static_cast<void>(plan); }

public:
    explicit DefaultEventHandler(size_t verbosity = 0) : EventHandlerBase<DefaultEventHandler<Kind, Stats>, Kind, Stats>(verbosity) {}

    static std::shared_ptr<DefaultEventHandler<Kind, Stats>> create(size_t verbosity = 0)
    { return std::make_shared<DefaultEventHandler<Kind, Stats>>(verbosity); }
};

template<TaskKind Kind, std::copy_constructible Stats = tyr::planning::Statistics>
using EventHandlerPtr = std::shared_ptr<EventHandler<Kind, Stats>>;

template<TaskKind Kind, std::copy_constructible Stats = tyr::planning::Statistics>
using DefaultEventHandlerPtr = std::shared_ptr<DefaultEventHandler<Kind, Stats>>;

}  // namespace tyr::planning::serialized

#endif
