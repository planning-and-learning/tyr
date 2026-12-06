// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/astar_eager/event_handler.hpp"

#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <fmt/ostream.h>
#include <yggdrasil/formatting/cista_formatters.hpp>
#include <yggdrasil/formatting/formatter.hpp>

namespace tyr::planning::astar_eager
{
namespace
{

template<TaskKind Kind>
class DefaultWorkerEventHandler final : public WorkerEventHandler<Kind>
{
public:
    explicit DefaultWorkerEventHandler(urd::index<Worker> index) : m_index(index) {}

    void on_expand_node(const NodeBuilderView<Kind>& node) override
    {
        fmt::print("[ASTAR][Worker {}] ----------------------------------------\n[ASTAR][Worker {}] Expanding node: {}\n\n",
                   static_cast<ygg::uint_t>(m_index.value),
                   static_cast<ygg::uint_t>(m_index.value),
                   node);
    }

    void on_generate_transition(const NodeBuilderView<Kind>&,
                                const TransitionLabel<Kind>& label,
                                const NodeBuilderView<Kind>& succ_node,
                                TransitionOutcome outcome) override
    {
        if (outcome != TransitionOutcome::OPENED && outcome != TransitionOutcome::RELAXED && outcome != TransitionOutcome::DEAD_END
            && outcome != TransitionOutcome::GOAL)
            return;
        fmt::print("[ASTAR][Worker {}] Action: {}\n[ASTAR][Worker {}] Successor node: {}\n\n",
                   static_cast<ygg::uint_t>(m_index.value),
                   label,
                   static_cast<ygg::uint_t>(m_index.value),
                   succ_node);
    }

private:
    urd::index<Worker> m_index;
};

}

template<TaskKind Kind>
DefaultEventHandler<Kind>::DefaultEventHandler(size_t verbosity) : m_verbosity(verbosity)
{
}

template<TaskKind Kind>
void DefaultEventHandler<Kind>::on_start_search(const NodeBuilderView<Kind>&, ygg::float_t f_value)
{
    m_progress_statistics.clear();
    if (m_verbosity < 1)
        return;
    fmt::print("[ASTAR] Search started.\n[ASTAR] Start node f_value: {}\n", f_value);
}

template<TaskKind Kind>
void DefaultEventHandler<Kind>::on_finish_f_layer(ygg::float_t f_value, const tyr::planning::Statistics& statistics)
{
    m_progress_statistics.add_snapshot(statistics);
    if (m_verbosity < 1)
        return;
    fmt::print("[ASTAR] Finished f-layer: {}\n", f_value);
}

template<TaskKind Kind>
void DefaultEventHandler<Kind>::on_end_search(SearchStatus, const tyr::planning::Statistics& statistics)
{
    if (m_verbosity < 1)
        return;
    fmt::print("[ASTAR] Search ended.\n{}\n{}\n", statistics, m_progress_statistics);
}

template<TaskKind Kind>
void DefaultEventHandler<Kind>::on_solved(const PlanBuilderView<DeterministicTag, Kind>& plan)
{
    if (m_verbosity < 1)
        return;
    fmt::print("[ASTAR] Plan found.\n[ASTAR] Plan cost: {}\n[ASTAR] Plan length: {}\n{}\n", plan.cost(), plan.length(), plan);
}

template<TaskKind Kind>
WorkerEventHandlerPtr<Kind> DefaultEventHandler<Kind>::make_worker(urd::index<Worker> index)
{
    if (m_verbosity < 2)
        return nullptr;
    return std::make_unique<DefaultWorkerEventHandler<Kind>>(index);
}

template<TaskKind Kind>
DefaultEventHandlerPtr<Kind> DefaultEventHandler<Kind>::create(size_t verbosity)
{ return std::make_shared<DefaultEventHandler<Kind>>(verbosity); }

template class DefaultEventHandler<LiftedTag>;
template class DefaultEventHandler<GroundTag>;

}
