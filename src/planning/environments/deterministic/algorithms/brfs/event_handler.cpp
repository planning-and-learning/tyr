// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/environments/deterministic/algorithms/brfs/event_handler.hpp"

#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <fmt/ostream.h>
#include <yggdrasil/core/chrono.hpp>
#include <yggdrasil/formatting/cista_formatters.hpp>
#include <yggdrasil/formatting/formatter.hpp>

namespace tyr::planning::brfs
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
        fmt::print("[BRFS][Worker {}] ----------------------------------------\n[BRFS][Worker {}] Expanding node: {}\n\n",
                   static_cast<ygg::uint_t>(m_index.value),
                   static_cast<ygg::uint_t>(m_index.value),
                   node);
    }

    void on_generate_transition(const NodeBuilderView<Kind>&,
                                const TransitionLabel<Kind>& label,
                                const NodeBuilderView<Kind>& succ_node,
                                TransitionOutcome outcome) override
    {
        if (outcome != TransitionOutcome::OPENED && outcome != TransitionOutcome::GOAL)
            return;

        fmt::print("[BRFS][Worker {}] Action: {}\n[BRFS][Worker {}] Successor node: {}\n\n",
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
void DefaultEventHandler<Kind>::on_start_search(const NodeBuilderView<Kind>& node)
{
    m_progress_statistics.clear();
    if (m_verbosity < 1)
        return;
    fmt::print("[BRFS] Search started.\n[BRFS] Start node: {}\n", node);
}

template<TaskKind Kind>
void DefaultEventHandler<Kind>::on_finish_layer(ygg::uint_t layer, const tyr::planning::Statistics& statistics)
{
    m_progress_statistics.add_snapshot(statistics);
    if (m_verbosity < 1)
        return;
    fmt::print("[BRFS] Finished layer: {} with num expanded states {} and num generated successors {} ({} ms)\n",
               layer,
               statistics.num_expanded(),
               statistics.num_generated_successors(),
               ygg::to_ms(statistics.current_search_time()));
}

template<TaskKind Kind>
void DefaultEventHandler<Kind>::on_end_search(tyr::planning::SearchStatus, const tyr::planning::Statistics& statistics)
{
    if (m_verbosity < 1)
        return;
    fmt::print("[BRFS] Search ended.\n{}\n{}\n", statistics, m_progress_statistics);
}

template<TaskKind Kind>
void DefaultEventHandler<Kind>::on_solved(const PlanBuilderView<DeterministicTag, Kind>& plan)
{
    if (m_verbosity < 1)
        return;
    fmt::print("[BRFS] Plan found.\n[BRFS] Plan cost: {}\n[BRFS] Plan length: {}\n{}\n", plan.cost(), plan.length(), plan);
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
