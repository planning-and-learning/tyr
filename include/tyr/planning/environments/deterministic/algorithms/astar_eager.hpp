// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_ASTAR_EAGER_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_ASTAR_EAGER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_options.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"

#include <boost/mp11.hpp>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <urd/elements/concepts.hpp>
#include <utility>

namespace tyr::planning::astar_eager
{

/// Whether parallel workers wait at a barrier before the search moves on to the next f-layer.
enum class LayerSynchronization : uint8_t
{
    BARRIER,
    NONE,
};

template<TaskKind Kind>
struct Options : SearchOptions<Kind, EventHandlerPtr<Kind>>
{
    CostMode cost_mode = CostMode::GENERAL;
    LayerSynchronization layer_synchronization = LayerSynchronization::BARRIER;
    /// The w >= 1 of f = g + w * h. With an admissible heuristic, a plan costs at most w times as much as an optimal one.
    ygg::float_t weight = 1;
    /// Only plans that cost less are searched for: the search is EXHAUSTED if there is none.
    ygg::float_t cost_bound = std::numeric_limits<ygg::float_t>::infinity();

    using fields = boost::mp11::mp_append<typename SearchOptions<Kind, EventHandlerPtr<Kind>>::fields,
                                          urd::Fields<urd::field<"cost_mode", &Options::cost_mode>,
                                                      urd::field<"layer_synchronization", &Options::layer_synchronization>,
                                                      urd::field<"weight", &Options::weight>,
                                                      urd::field<"cost_bound", &Options::cost_bound>>>;
};

/// The search in `environment` (a deterministic one: an environment that exists fits its task, temporal ones included).
template<TaskKind Kind>
SearchResult<Kind> find_solution(Environment<DeterministicTag, Kind>& environment, Heuristic<Kind>& heuristic, const Options<Kind>& options = Options<Kind>());

/// @brief Adapter that exposes the search through the generic solver interface: its environment and heuristic fixed when it is
/// made, its options its own.
template<TaskKind Kind>
class Solver
{
public:
    /// Over `environment` and `heuristic` (invalid_argument where either is none), with `options`.
    Solver(std::shared_ptr<Environment<DeterministicTag, Kind>> environment, HeuristicPtr<Kind> heuristic, Options<Kind> options_ = {}) :
        m_options(std::move(options_)),
        m_environment(std::move(environment)),
        m_heuristic(std::move(heuristic))
    {
        if (!m_environment)
            throw std::invalid_argument("astar_eager::Solver: environment is required.");
        if (!m_heuristic)
            throw std::invalid_argument("astar_eager::Solver: heuristic is required.");
    }

    /// Its options, which each solve() runs with.
    [[nodiscard]] Options<Kind>& options() noexcept { return m_options; }

    [[nodiscard]] const Options<Kind>& options() const noexcept { return m_options; }

    /// Whether its searches run over several processes.
    [[nodiscard]] bool is_distributed() const noexcept { return m_options.num_distributed_search_workers > 1; }

    [[nodiscard]] const std::shared_ptr<Environment<DeterministicTag, Kind>>& environment() const noexcept { return m_environment; }

    [[nodiscard]] const HeuristicPtr<Kind>& heuristic() const noexcept { return m_heuristic; }

    /// The state repository its nodes are of: its environment's.
    [[nodiscard]] StateRepository<Kind>& state_repository() const { return *m_environment->state_repository(); }

    OwnedUnextendedNodeBuilderView<Kind> normalize_start_node(std::optional<OwnedUnextendedNodeBuilderView<Kind>> start_node)
    {
        if (!start_node)
            start_node = m_options.start_node;

        const auto node = tyr::planning::normalize_start_node(*m_environment, start_node);
        return urd::resolve(keyed_node<Kind>(urd::resolve(node, state_repository())), state_repository());
    }

    SearchResult<Kind> solve() { return find_solution(*m_environment, *m_heuristic, m_options); }

private:
    Options<Kind> m_options;
    std::shared_ptr<Environment<DeterministicTag, Kind>> m_environment;
    HeuristicPtr<Kind> m_heuristic;
};
}

#endif
