// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SIW_EVENT_HANDLER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SIW_EVENT_HANDLER_HPP_

#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw.hpp"
#include "tyr/planning/environments/deterministic/algorithms/serialized.hpp"
#include "tyr/planning/environments/deterministic/algorithms/siw/statistics.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"

#include <fmt/base.h>
#include <memory>

namespace tyr::planning::siw
{

template<TaskKind Kind>
class EventHandler : public serialized::EventHandler<Kind, iw::Statistics<Kind>>
{
public:
    [[nodiscard]] virtual const Statistics<Kind>& statistics() const = 0;
};

template<TaskKind Kind>
class DefaultEventHandler;

template<typename Derived, TaskKind Kind>
class EventHandlerBase : public EventHandler<Kind>
{
private:
    Statistics<Kind> m_statistics;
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

    void add_subsearch_statistics(const tyr::planning::Statistics& search_statistics, const iw::Statistics<Kind>& solver_statistics) override
    {
        static_cast<void>(search_statistics);
        if (auto arity = solver_statistics.solution_arity())
            m_statistics.add_effective_width(*arity);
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

    [[nodiscard]] const Statistics<Kind>& statistics() const override { return m_statistics; }
};

template<TaskKind Kind>
class DefaultEventHandler : public EventHandlerBase<DefaultEventHandler<Kind>, Kind>
{
private:
    friend class EventHandlerBase<DefaultEventHandler<Kind>, Kind>;

    void on_start_search_impl() const { fmt::print("[SIW] Search started.\n"); }

    void on_start_subsearch_impl(ygg::uint_t subsearch_index) const { fmt::print("[SIW] Start subsearch: {}\n", subsearch_index); }

    void on_end_subsearch_impl(ygg::uint_t subsearch_index, SearchStatus status) const
    {
        static_cast<void>(subsearch_index);
        static_cast<void>(status);
    }

    void on_end_search_impl(SearchStatus status, const tyr::planning::Statistics& statistics) const
    {
        static_cast<void>(status);
        fmt::print("[SIW] Search ended.\n{}\n{}\n", statistics, this->statistics());
    }

    void on_solved_impl(const PlanBuilderView<DeterministicTag, Kind>& plan) const
    { fmt::print("[SIW] Plan found.\n[SIW] Plan cost: {}\n[SIW] Plan length: {}\n{}\n", plan.cost(), plan.size(), plan); }

public:
    explicit DefaultEventHandler(size_t verbosity = 0) : EventHandlerBase<DefaultEventHandler<Kind>, Kind>(verbosity) {}

    static std::shared_ptr<DefaultEventHandler<Kind>> create(size_t verbosity = 0) { return std::make_shared<DefaultEventHandler<Kind>>(verbosity); }
};

template<TaskKind Kind>
using EventHandlerPtr = std::shared_ptr<EventHandler<Kind>>;

template<TaskKind Kind>
using DefaultEventHandlerPtr = std::shared_ptr<DefaultEventHandler<Kind>>;

}  // namespace tyr::planning::siw

#endif
