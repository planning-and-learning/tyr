// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_STATE_STORAGE_HPP_
#define TYR_PLANNING_STATES_STORAGES_STATE_STORAGE_HPP_

#include "tyr/containers.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/storages/policies/config.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <fmt/format.h>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <tuple>
#include <urd/config.hpp>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/data.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <urd/format.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace tyr::planning
{

/**
 * Context
 */

template<TaskKind Kind, typename Tag, bool ThreadSafe = false>
struct StateStorageContext;

/**
 * Repositories
 */

/// What interns a state component's builder (urd::builder<T, Task<Kind>>: a FactStorage, AtomStorage or NumericStorage)
/// into its record (insert: the handle the record holds) and opens a record as its builder (unpack), in the storage of
/// the policy Tag.
template<typename T, typename Tag, bool ThreadSafe = false>
class StateComponentRepository;

/**
 * Unpacked
 */

/// Where a task's state components lie in its packed states; only ground tasks lay out anything.
template<TaskKind Kind>
struct StateLayout
{
    explicit StateLayout(const Task<Kind>&) noexcept {}
};

/// A state's bits by position (derived atoms; a lifted state's binary fluent variables): a dense set, equal and hashed
/// by its keys however many words it keeps. The rows of the TreeBitset pool are these, so they go in and come back by
/// their words.
using StateBits = urd::Store<urd::set<ygg::uint_t>, urd::dense, urd::sorted>;

/// A state's bits as its storage's record holds them, flat: the words of their dense set (StateBits), which is their
/// built form.
struct StateBitWords
{
    urd::flat_vector<urd::word_t> words;

    /// The words of built bits (a builder's, written into its record: urd's AssignsBuilt).
    StateBitWords& operator=(const StateBits& bits)
    {
        const auto significant = bits.significant_words();
        words.set(significant.begin(), significant.end());
        return *this;
    }

    static constexpr std::string_view name = "StateBitWords";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"words", &StateBitWords::words>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::Members<&StateBitWords::words> {}; }
};

/// Whether S is a state's storage (its fluent facts, derived atoms, numeric values or agenda), stored in a pool of its state
/// repository under the pool's handle.
template<typename S>
concept StateStorageKind = S::state_storage;

/// The pool of a state's storage S: the component repository of the build's storage policy, shared by the workers of a
/// state repository (thread-safe).
template<typename S>
using StoragePool = StateComponentRepository<S, StateStoragePolicyTag, true>;

/// The set of a storage context Context that holds the storages S and names each by its handle (type): declared beside
/// each policy's context and by the policy-wide pools (numeric values, temporal parts). The handle is read from it, not
/// from the pool, whose own declarations name the key of S while the pool is being defined.
template<typename S, typename Context>
struct StorageSet;

/// The task kind of a state's storage S<Kind>.
template<typename S>
struct storage_kind_of;

template<template<TaskKind> class S, TaskKind Kind>
struct storage_kind_of<S<Kind>>
{
    using type = Kind;
};

/// The handle that names a state's storage S in the build's policy: its set's (StorageSet), which its pool names it by.
template<typename S>
using StorageHandle = typename StorageSet<S, StateStorageContext<typename storage_kind_of<S>::type, StateStoragePolicyTag, true>>::type::handle_type;

/// A pool's lookup of a builder as find_built gives it: the key of the handle its set found, none where the set found
/// none (the key of the none handle is none).
template<typename S, typename Handle>
[[nodiscard]] std::optional<urd::key<S>> found_key(Handle handle)
{
    const auto key = urd::key<S>(handle);
    if (key.is_none())
        return std::nullopt;
    return key;
}

/// What a lookup of a stored storage hands out (urd::compressed_form): its pool and its key there, by value; its fields
/// read unpacked, in their built form, as a builder holds them.
template<typename S, typename Pool>
class StoredStorage
{
    const Pool* m_pool;
    urd::key<S> m_key;

public:
    StoredStorage(const Pool& pool, urd::key<S> key) noexcept : m_pool(&pool), m_key(key) {}

    [[nodiscard]] const Pool& pool() const noexcept { return *m_pool; }

    [[nodiscard]] urd::key<S> key() const noexcept { return m_key; }
};

}

namespace urd
{

/// A state's storage is stored compressed in its pool: a lookup hands out its reader (StoredStorage), its values read
/// from the pool, unpacked into their built form (every storage has one field), and it is named by the pool's handle (a
/// key of one part; none is a handle's default).
template<::tyr::planning::StateStorageKind S>
struct compressed_form<S>
{
    using ref = ::tyr::planning::StoredStorage<S, ::tyr::planning::StoragePool<S>>;
    using key_value = ::tyr::planning::StorageHandle<S>;
    static constexpr key_value none = key_value {};

    template<auto Member>
    [[nodiscard]] static auto read(const ref& stored)
    { return stored.pool().unpack(stored.key()); }
};

/// A state's storage is built as its builder, held in place by the state's builder (a state builder is its storages):
/// none is a child, so a state builder is always unpacked. It is made only through its context (no assign): a storage's
/// record lies in its pool.
template<::tyr::planning::StateStorageKind S, typename C>
struct built_form<key<S>, C>
{
    using type = builder<S, C>;
};

/// A state's bits are built as their dense set, the words a record holds written into it (in place: its buffer kept).
template<typename C>
struct built_form<::tyr::planning::StateBitWords, C>
{
    using type = ::tyr::planning::StateBits;

    static void assign(const ::tyr::planning::StateBitWords& bits, type& into)
    { into.assign_words(std::span<const word_t>(bits.words.data(), bits.words.size())); }
};

}  // namespace urd

#endif
