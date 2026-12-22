// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_MPI_TRANSPORT_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_MPI_TRANSPORT_HPP_

#include <cstddef>
#include <cstring>
#include <memory>
#include <span>
#include <type_traits>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning::detail
{

using Bytes = urd::Store<urd::sequence<std::byte>>;

template<typename T>
    requires std::is_trivially_copyable_v<T>
void write_bytes(Bytes& bytes, std::size_t offset, const T& value)
{ std::memcpy(std::to_address(bytes.begin() + static_cast<std::ptrdiff_t>(offset)), &value, sizeof(T)); }

template<typename T>
    requires std::is_trivially_copyable_v<T>
void append_bytes(Bytes& bytes, const T& value)
{
    const auto offset = bytes.size();
    bytes.resize(offset + sizeof(T));
    write_bytes(bytes, offset, value);
}

template<typename T>
    requires std::is_trivially_copyable_v<T>
T read_bytes(std::span<const std::byte>& bytes)
{
    auto value = T {};
    std::memcpy(&value, std::to_address(bytes.begin()), sizeof(T));
    bytes = bytes.subspan(sizeof(T));
    return value;
}

/// MPI_COMM_WORLD, used by one thread at a time. MPI is initialized on first use (and finalized at exit) unless the
/// process initialized it already.
class MpiTransport
{
public:
    static constexpr int data_tag = 1;
    static constexpr int stop_tag = 2;

    MpiTransport();
    ~MpiTransport();
    MpiTransport(const MpiTransport&) = delete;
    MpiTransport& operator=(const MpiTransport&) = delete;
    MpiTransport(MpiTransport&&) = delete;
    MpiTransport& operator=(MpiTransport&&) = delete;

    [[nodiscard]] std::size_t rank() const noexcept;
    [[nodiscard]] std::size_t size() const noexcept;

    /// Sends `bytes` without blocking; the transport keeps them until the send completes.
    void send(std::size_t destination, int tag, Bytes bytes);
    /// Receives one message if one has arrived.
    bool receive(int& source, int& tag, Bytes& bytes);
    /// Frees completed sends.
    void progress_sends();
    void wait_sends();

    /// A non-blocking all-gather of equally sized entries.
    void start_round(std::span<const std::byte> entry);
    [[nodiscard]] bool round_pending() const noexcept;
    /// Whether the round started completed; its entries, rank by rank, are then `round()`.
    bool test_round();
    [[nodiscard]] std::span<const std::byte> round() const noexcept;

    void broadcast(Bytes& bytes, std::size_t root);
    void allgather(std::span<const std::byte> entry, Bytes& entries);

    [[noreturn]] static void abort() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};

}

#endif
