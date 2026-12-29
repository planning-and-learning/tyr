// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_GBFS_LAZY_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_options.hpp"
#include "tyr/planning/environments/deterministic/algorithms/utils.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"

#include <boost/mp11.hpp>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <urd/elements/concepts.hpp>
#include <utility>

namespace tyr::planning::gbfs_lazy
{

/// Default of Options::boost_preferred_queue: the boost given to the preferred queue when search makes progress.
inline constexpr ygg::uint_t default_boost_preferred_queue = 1000;

template<TaskKind Kind>
struct Options : SearchOptions<Kind, EventHandlerPtr<Kind>>
{
    CostMode cost_mode = CostMode::GENERAL;
    bool use_preferred_actions = true;
    ygg::uint_t boost_preferred_queue = default_boost_preferred_queue;

    using fields = boost::mp11::mp_append<typename SearchOptions<Kind, EventHandlerPtr<Kind>>::fields,
                                          urd::Fields<urd::field<"cost_mode", &Options::cost_mode>,
                                                      urd::field<"use_preferred_actions", &Options::use_preferred_actions>,
                                                      urd::field<"boost_preferred_queue", &Options::boost_preferred_queue>>>;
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
            throw std::invalid_argument("gbfs_lazy::Solver: environment is required.");
        if (!m_heuristic)
            throw std::invalid_argument("gbfs_lazy::Solver: heuristic is required.");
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
