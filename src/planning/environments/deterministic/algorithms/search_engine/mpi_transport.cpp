// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "mpi_transport.hpp"

#include "tyr/planning/environments/deterministic/algorithms/distributed.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <memory>
#include <mpi.h>
#include <stdexcept>
#include <utility>

namespace tyr::planning
{
namespace
{
void initialize_mpi()
{
    auto initialized = 0;
    MPI_Initialized(&initialized);
    if (initialized)
        return;
    auto provided = 0;
    MPI_Init_thread(nullptr, nullptr, MPI_THREAD_SERIALIZED, &provided);
    // Without room for the handler, MPI is not finalized: nothing to do about it.
    static_cast<void>(std::atexit(
        []
        {
            auto finalized = 0;
            MPI_Finalized(&finalized);
            if (!finalized)
                MPI_Finalize();
        }));
}

/// `size` as an MPI count.
int count_of(std::size_t size)
{
    if (size > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        throw std::runtime_error("MPI message too large.");
    return static_cast<int>(size);
}
}

std::size_t distributed_rank()
{
    initialize_mpi();
    auto rank = 0;
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    return static_cast<std::size_t>(rank);
}

std::size_t distributed_size()
{
    initialize_mpi();
    auto size = 0;
    MPI_Comm_size(MPI_COMM_WORLD, &size);
    return static_cast<std::size_t>(size);
}

namespace detail
{

struct MpiTransport::Impl
{
    struct PendingSend
    {
        Bytes bytes;
        MPI_Request request;
    };

    std::size_t rank {};
    std::size_t size {};
    urd::Store<urd::sequence<std::unique_ptr<PendingSend>>> sends;
    Bytes round_entry;
    Bytes round_entries;
    MPI_Request round_request = MPI_REQUEST_NULL;
};

MpiTransport::MpiTransport() : m_impl(std::make_unique<Impl>())
{
    m_impl->rank = distributed_rank();
    m_impl->size = distributed_size();
    // MPI can have been initialized elsewhere, with another level.
    auto provided = 0;
    MPI_Query_thread(&provided);
    if (provided < MPI_THREAD_SERIALIZED)
        throw std::runtime_error("Distributed search requires MPI initialized with MPI_THREAD_SERIALIZED or MPI_THREAD_MULTIPLE.");
}

MpiTransport::~MpiTransport() { wait_sends(); }

std::size_t MpiTransport::rank() const noexcept { return m_impl->rank; }

std::size_t MpiTransport::size() const noexcept { return m_impl->size; }

void MpiTransport::send(std::size_t destination, int tag, Bytes bytes)
{
    auto pending = std::make_unique<Impl::PendingSend>(Impl::PendingSend { std::move(bytes), MPI_REQUEST_NULL });
    MPI_Isend(std::to_address(pending->bytes.begin()),
              count_of(pending->bytes.size()),
              MPI_BYTE,
              static_cast<int>(destination),
              tag,
              MPI_COMM_WORLD,
              &pending->request);
    m_impl->sends.push_back(std::move(pending));
}

bool MpiTransport::receive(int& source, int& tag, Bytes& bytes)
{
    auto flag = 0;
    auto status = MPI_Status {};
    MPI_Iprobe(MPI_ANY_SOURCE, MPI_ANY_TAG, MPI_COMM_WORLD, &flag, &status);
    if (!flag)
        return false;
    auto count = 0;
    MPI_Get_count(&status, MPI_BYTE, &count);
    bytes.resize(static_cast<std::size_t>(count));
    MPI_Recv(std::to_address(bytes.begin()), count, MPI_BYTE, status.MPI_SOURCE, status.MPI_TAG, MPI_COMM_WORLD, MPI_STATUS_IGNORE);
    source = status.MPI_SOURCE;
    tag = status.MPI_TAG;
    return true;
}

void MpiTransport::progress_sends()
{
    auto& sends = m_impl->sends;
    sends.erase(std::remove_if(sends.begin(),
                               sends.end(),
                               [](auto& pending)
                               {
                                   auto flag = 0;
                                   MPI_Test(&pending->request, &flag, MPI_STATUS_IGNORE);
                                   return flag != 0;
                               }),
                sends.end());
}

void MpiTransport::wait_sends()
{
    for (auto& pending : m_impl->sends)
        MPI_Wait(&pending->request, MPI_STATUS_IGNORE);  // NOLINT(clang-analyzer-optin.mpi.MPI-Checker): started by send()
    m_impl->sends.clear();
}

void MpiTransport::start_round(std::span<const std::byte> entry)
{
    m_impl->round_entry.assign(entry.begin(), entry.end());
    m_impl->round_entries.resize(entry.size() * m_impl->size);
    MPI_Iallgather(std::to_address(m_impl->round_entry.begin()),
                   count_of(entry.size()),
                   MPI_BYTE,
                   std::to_address(m_impl->round_entries.begin()),
                   count_of(entry.size()),
                   MPI_BYTE,
                   MPI_COMM_WORLD,
                   &m_impl->round_request);
}

bool MpiTransport::round_pending() const noexcept { return m_impl->round_request != MPI_REQUEST_NULL; }

bool MpiTransport::test_round()
{
    auto flag = 0;
    MPI_Test(&m_impl->round_request, &flag, MPI_STATUS_IGNORE);
    return flag != 0;
}

std::span<const std::byte> MpiTransport::round() const noexcept { return m_impl->round_entries; }

void MpiTransport::broadcast(Bytes& bytes, std::size_t root)
{
    auto size = static_cast<std::uint64_t>(bytes.size());
    MPI_Bcast(&size, 1, MPI_UINT64_T, static_cast<int>(root), MPI_COMM_WORLD);
    bytes.resize(static_cast<std::size_t>(size));
    MPI_Bcast(std::to_address(bytes.begin()), count_of(bytes.size()), MPI_BYTE, static_cast<int>(root), MPI_COMM_WORLD);
}

void MpiTransport::allgather(std::span<const std::byte> entry, Bytes& entries)
{
    entries.resize(entry.size() * m_impl->size);
    MPI_Allgather(std::to_address(entry.begin()),
                  count_of(entry.size()),
                  MPI_BYTE,
                  std::to_address(entries.begin()),
                  count_of(entry.size()),
                  MPI_BYTE,
                  MPI_COMM_WORLD);
}

void MpiTransport::abort() noexcept
{
    MPI_Abort(MPI_COMM_WORLD, 1);
    std::abort();
}

}
}
