// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_DISTRIBUTED_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_DISTRIBUTED_HPP_

#include "engine.hpp"
#include "mpi_transport.hpp"
#include "state_messages.hpp"
#include "tyr/planning/environments/deterministic/algorithms/search_space/parallel.hpp"
#include "tyr/planning/environments/deterministic/algorithms/statistics.hpp"
#include "tyr/planning/states/worker_state_index.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning::detail
{

/// A process of a distributed search with nothing to do: its least priority and number of open entries.
struct ProcessIdle
{
    ygg::float_t min_priority;
    size_t num_open_entries;
};

/// The processes of a distributed search (MPI ranks, numbered workers process by process) and what passes between
/// them: the deliveries to another process's workers, batched per process, and the rounds in which the processes
/// decide together. A process joins a round when it has nothing to do or has stopped. A layer is done when, in two
/// consecutive rounds, every process had nothing to do, did nothing in between, and every delivery sent was received.
/// A process that stops on its own (goal, time, failure) tells the others. Communication ends when every process
/// stopped and every message was received.
template<TaskKind Kind>
class Distribution
{
public:
    /// `fingerprint`: the task's message vocabulary, which every process must share.
    Distribution(size_t num_processes, size_t num_local_workers, uint64_t fingerprint) : m_num_local_workers(num_local_workers)
    {
        if (m_transport.size() != num_processes)
            throw std::invalid_argument("num_distributed_search_workers must equal the number of MPI processes (mpiexec -n).");
        auto fingerprints = Bytes {};
        m_transport.allgather(std::as_bytes(std::span(&fingerprint, 1)), fingerprints);
        for (size_t rank = 0; rank < m_transport.size(); ++rank)
        {
            auto in = std::span<const std::byte>(fingerprints).subspan(rank * sizeof(fingerprint));
            if (read_bytes<uint64_t>(in) != fingerprint)
                throw std::runtime_error("The processes' tasks differ: their states, atoms or objects are numbered apart.");
        }
        for (size_t i = 0; i < num_processes; ++i)
            m_outboxes.push_back(std::make_unique<Outbox>());
    }

    [[nodiscard]] size_t num_global_workers() const noexcept { return m_num_local_workers * m_transport.size(); }

    [[nodiscard]] size_t first_worker() const noexcept { return m_transport.rank() * m_num_local_workers; }

    /// Queues a delivery, encoded as [length, worker, ...], to a worker of process `rank`.
    void send(size_t rank, std::span<const std::byte> record)
    {
        {
            auto& outbox = *m_outboxes[rank];
            const auto lock = std::lock_guard(outbox.mutex);
            outbox.bytes.insert(outbox.bytes.end(), record.begin(), record.end());
            ++outbox.count;
        }
        notify();
    }

    /// Wakes the communication loop: something to send, or this process became idle.
    void notify() { m_communication.notify_one(); }

    void count_activity() noexcept { m_activity.fetch_add(1, std::memory_order_relaxed); }

    /// Runs until every process stopped. `execution` answers whether this process is idle, hands it the deliveries
    /// received, and takes the decisions.
    template<typename Execution, typename Engine>
    void communicate(Execution& execution, Engine& engine)
    {
        auto stops_sent = uint64_t { 0 };
        auto stops_received = uint64_t { 0 };
        auto terminal_known = false;
        auto previous = std::optional<std::array<uint64_t, 3>> {};
        auto bytes = Bytes {};
        while (true)
        {
            auto active = false;
            if (!execution.running() && !terminal_known)
            {
                for (size_t rank = 0; rank < m_transport.size(); ++rank)
                {
                    if (rank == m_transport.rank())
                        continue;
                    auto stop = Bytes {};
                    append_bytes(stop, execution.status());
                    m_transport.send(rank, MpiTransport::stop_tag, std::move(stop));
                    ++stops_sent;
                }
                terminal_known = true;
            }

            for (size_t rank = 0; rank < m_outboxes.size(); ++rank)
            {
                auto out = Bytes {};
                auto count = uint64_t { 0 };
                {
                    auto& outbox = *m_outboxes[rank];
                    const auto lock = std::lock_guard(outbox.mutex);
                    std::swap(out, outbox.bytes);
                    std::swap(count, outbox.count);
                }
                if (count == 0)
                    continue;
                active = true;
                if (execution.running())
                {
                    m_sent.fetch_add(count, std::memory_order_relaxed);
                    m_transport.send(rank, MpiTransport::data_tag, std::move(out));
                }
            }
            m_transport.progress_sends();

            auto source = 0;
            auto tag = 0;
            while (m_transport.receive(source, tag, bytes))
            {
                active = true;
                if (tag == MpiTransport::stop_tag)
                {
                    ++stops_received;
                    terminal_known = true;
                    auto in = std::span<const std::byte>(bytes);
                    execution.stop(engine, read_bytes<SearchStatus>(in));
                }
                else
                    m_received.fetch_add(execution.dispatch(engine, bytes), std::memory_order_relaxed);
            }

            if (!m_transport.round_pending())
            {
                const auto idle = !execution.running() ? std::optional<ProcessIdle>(ProcessIdle { std::numeric_limits<ygg::float_t>::infinity(), 0 }) :
                                  outboxes_empty()     ? execution.idle() :
                                                         std::nullopt;
                if (idle)
                {
                    const auto counts = std::array<uint64_t, 3> { m_sent.load(), m_received.load(), m_activity.load() };
                    const auto entry = RoundEntry {
                        .sent = counts[0],
                        .received = counts[1],
                        .stops_sent = stops_sent,
                        .stops_received = stops_received,
                        .num_open_entries = idle->num_open_entries,
                        .min_priority = idle->min_priority,
                        .incumbent = execution.incumbent_cost(),
                        .goal = execution.goal().value_or(WorkerStateIndex<Kind> {}),
                        .status = execution.status(),
                        .idle = execution.running(),
                        .changed = previous != counts,
                    };
                    previous = counts;
                    m_transport.start_round(std::as_bytes(std::span(&entry, 1)));
                }
            }
            else if (m_transport.test_round())
            {
                active = true;
                if (decide(execution, engine, terminal_known))
                    break;
            }

            if (!active)
            {
                auto lock = std::unique_lock(m_communication_mutex);
                m_communication.wait_for(lock, poll_interval);
            }
        }
        m_transport.wait_sends();
    }

    /// Sums the statistics of all processes (their states and memory included).
    void reduce_statistics(Statistics& statistics)
    {
        static_assert(std::is_trivially_copyable_v<Statistics>);
        auto entries = Bytes {};
        m_transport.allgather(std::as_bytes(std::span(&statistics, 1)), entries);
        // Its own first: its search's start and end stay.
        auto total = statistics;
        auto num_registered_states = statistics.num_registered_states();
        auto state_storage_memory_usage = statistics.state_storage_memory_usage();
        for (size_t rank = 0; rank < m_transport.size(); ++rank)
        {
            if (rank == m_transport.rank())
                continue;
            auto other = Statistics {};
            std::memcpy(&other, std::to_address(entries.begin() + static_cast<std::ptrdiff_t>(rank * sizeof(Statistics))), sizeof(Statistics));
            total.add(other);
            num_registered_states += other.num_registered_states();
            state_storage_memory_usage += other.state_storage_memory_usage();
        }
        total.set_num_registered_states(num_registered_states);
        total.set_state_storage_memory_usage(state_storage_memory_usage);
        statistics = total;
    }

    /// The goal's trajectory, in every process: each state broadcast by the process owning it (its search node's parent,
    /// g value and accumulators with it) and registered in this process's first worker.
    template<typename Engine>
    urd::Store<urd::sequence<TrajectoryNode<Kind>>> collect_trajectory(Engine& engine, WorkerStateIndex<Kind> goal)
    {
        auto& root = engine.worker(urd::index<Worker>(0));
        auto& repository = *root.state_repository;
        auto trajectory = urd::Store<urd::sequence<TrajectoryNode<Kind>>> {};
        auto bytes = Bytes {};
        for (auto current = goal; !current.is_max();)
        {
            const auto global = static_cast<size_t>(static_cast<ygg::uint_t>(current.worker.value));
            const auto owner_rank = global / m_num_local_workers;
            bytes.clear();
            if (owner_rank == m_transport.rank())
            {
                auto& owner = engine.worker(urd::index<Worker>(static_cast<ygg::uint_t>(global % m_num_local_workers)));
                const auto& node = owner.search_node(current.state);
                append_bytes(bytes, node.parent_state);
                append_bytes(bytes, static_cast<ygg::float_t>(node.g_value));
                append_bytes(bytes, node.accumulators);
                encode_state<Kind>(bytes, urd::resolve(*owner.state_repository->registered_state(current.state), *owner.state_repository));
            }
            m_transport.broadcast(bytes, owner_rank);

            auto in = std::span<const std::byte>(bytes);
            current = read_bytes<WorkerStateIndex<Kind>>(in);
            const auto g_value = read_bytes<ygg::float_t>(in);
            const auto accumulators = read_bytes<Accumulators>(in);
            auto state = repository.state_builder();
            decode_state<Kind>(in, *state, repository, root.builder);
            if (!register_successor_state(*root.successor_generator, repository, *root.axiom_evaluator, *state))
                throw std::logic_error("Plan reconstruction could not register a state of another process.");
            trajectory.push_back(TrajectoryNode<Kind> { urd::resolve(*state, repository).pack().index(), g_value, accumulators });
        }
        std::ranges::reverse(trajectory);
        return trajectory;
    }

private:
    /// How long the communication loop sleeps with nothing to do before polling MPI again.
    static constexpr auto poll_interval = std::chrono::microseconds(50);

    struct Outbox
    {
        // Justification: the workers append, the communication loop takes.
        std::mutex mutex;
        Bytes bytes;
        uint64_t count { 0 };
    };

    /// One process's part of a round.
    struct RoundEntry
    {
        uint64_t sent;
        uint64_t received;
        uint64_t stops_sent;
        uint64_t stops_received;
        uint64_t num_open_entries;
        ygg::float_t min_priority;
        ygg::float_t incumbent;
        WorkerStateIndex<Kind> goal;
        SearchStatus status;
        bool idle;
        bool changed;
    };

    bool outboxes_empty()
    {
        return std::ranges::all_of(m_outboxes,
                                   [](auto& outbox)
                                   {
                                       const auto lock = std::lock_guard(outbox->mutex);
                                       return outbox->count == 0;
                                   });
    }

    /// What every process concludes alike from the round just completed; whether communication ends.
    template<typename Execution, typename Engine>
    bool decide(Execution& execution, Engine& engine, bool& terminal_known)
    {
        const auto round = m_transport.round();
        auto entries = urd::Store<urd::sequence<RoundEntry>> {};
        entries.resize(round.size() / sizeof(RoundEntry));
        std::memcpy(std::to_address(entries.begin()), std::to_address(round.begin()), round.size());

        auto sent = uint64_t { 0 };
        auto received = uint64_t { 0 };
        auto stops_sent = uint64_t { 0 };
        auto stops_received = uint64_t { 0 };
        auto num_open_entries = uint64_t { 0 };
        auto min_priority = std::numeric_limits<ygg::float_t>::infinity();
        auto all_terminal = true;
        auto quiescent = true;
        auto failed = false;
        auto solved = false;
        const RoundEntry* best = nullptr;
        const RoundEntry* terminal = nullptr;
        for (const auto& entry : entries)
        {
            sent += entry.sent;
            received += entry.received;
            stops_sent += entry.stops_sent;
            stops_received += entry.stops_received;
            num_open_entries += entry.num_open_entries;
            min_priority = std::min(min_priority, entry.min_priority);
            all_terminal = all_terminal && entry.status != SearchStatus::IN_PROGRESS;
            quiescent = quiescent && entry.idle && !entry.changed;
            failed = failed || entry.status == SearchStatus::FAILED;
            solved = solved || entry.status == SearchStatus::SOLVED;
            if (!terminal && entry.status != SearchStatus::IN_PROGRESS)
                terminal = &entry;
            if (!entry.goal.is_max() && (!best || entry.incumbent < best->incumbent))
                best = &entry;
        }
        const auto best_goal = best ? std::optional(std::pair(best->goal, best->incumbent)) : std::nullopt;

        if (all_terminal)
        {
            if (sent != received || stops_sent != stops_received)
                return false;
            const auto status = failed ? SearchStatus::FAILED : (best && solved) ? SearchStatus::SOLVED : terminal->status;
            execution.finish(engine, status, status == SearchStatus::SOLVED ? best_goal : std::nullopt);
            return true;
        }
        if (terminal)
        {
            terminal_known = true;
            execution.stop(engine, terminal->status);
            return false;
        }
        if (!quiescent || sent != received)
            return false;

        if (best && (num_open_entries == 0 || min_priority >= best->incumbent))
        {
            terminal_known = true;
            execution.finish(engine, SearchStatus::SOLVED, best_goal);
        }
        else if (num_open_entries == 0)
        {
            terminal_known = true;
            execution.finish(engine, SearchStatus::EXHAUSTED, std::nullopt);
        }
        else
            execution.advance_layer(engine, min_priority);
        return false;
    }

    MpiTransport m_transport;
    size_t m_num_local_workers;
    urd::Store<urd::sequence<std::unique_ptr<Outbox>>> m_outboxes;
    /// Deliveries sent and received, and work done (expansions, acceptances).
    std::atomic<uint64_t> m_sent { 0 };
    std::atomic<uint64_t> m_received { 0 };
    std::atomic<uint64_t> m_activity { 0 };
    // Justification: lets the communication loop sleep until there is something to send or this process is idle.
    std::mutex m_communication_mutex;
    std::condition_variable m_communication;
};

}

#endif
