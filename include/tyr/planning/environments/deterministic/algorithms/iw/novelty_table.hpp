// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_NOVELTY_TABLE_HPP_
#define TYR_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_IW_NOVELTY_TABLE_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/algorithms/iw/utils.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning::iw
{

using AtomIndexList = urd::Store<urd::sequence<ygg::uint_t>>;
using TupleIndex = uint64_t;

namespace detail
{

template<size_t Arity>
struct NoveltyTableStorage
{
    // Justification: protects all novelty bits while one state is tested and inserted, so concurrent workers cannot both report the same tuple as novel.
    // A lock is required across every arity lane to preserve exact state-level novelty; shard only if profiling justifies a different algorithm.
    mutable std::mutex mutex;
    std::array<urd::Store<urd::set<TupleIndex>, urd::dense>, Arity + 1> seen_by_arity;  ///< the ranks seen, per tuple size
};

}

template<size_t Arity>
inline bool validate_tuple(std::span<const ygg::uint_t> tuple)
{
    if (tuple.size() > Arity)
        return false;

    for (auto i = size_t { 1 }; i < tuple.size(); ++i)
        if (tuple[i - 1] >= tuple[i])
            return false;

    return true;
}

/// The binomial coefficient (n choose k), k > 0, computed as ((n-k+1) * (n-k+2) / 2 * ...) * n / k so every division is exact.
inline TupleIndex choose(ygg::uint_t n, size_t k)
{
    assert(k > 0);
    if (n < k)
        return 0;

    auto result = TupleIndex { n - k + 1 };
    for (auto j = size_t { 2 }; j <= k; ++j)
    {
        const auto m = TupleIndex { n - k + j };
        if (result > std::numeric_limits<TupleIndex>::max() / m)
            throw std::overflow_error("iw::choose(...): tuple index overflow.");
        result = result * m / j;
    }
    return result;
}

/// @brief Rank a canonical tuple of atom indices using the combinadic number system.
///
/// The tuple must be strictly increasing. The rank is independent of the
/// currently known number of atoms, hence old ranks remain stable when new atoms
/// are encountered.
template<size_t Arity>
inline TupleIndex rank_tuple(std::span<const ygg::uint_t> tuple)
{
    assert(validate_tuple<Arity>(tuple));
    auto result = TupleIndex { 0 };
    for (auto k = std::min(tuple.size(), Arity); k > 0; --k)
    {
        const auto summand = choose(tuple[k - 1], k);
        if (summand > std::numeric_limits<TupleIndex>::max() - result)
            throw std::overflow_error("iw::rank_tuple(...): tuple index overflow.");
        result += summand;
    }
    return result;
}

template<size_t Arity, typename Callback>
void for_each_tuple(const AtomIndexList& atoms, size_t tuple_size, size_t atom_pos, size_t tuple_pos, std::array<ygg::uint_t, Arity>& tuple, Callback& callback)
    requires(Arity > 0)
{
    if (tuple_size > Arity || tuple_pos > tuple_size)
        return;

    if (tuple_pos == tuple_size)
    {
        callback(std::span<const ygg::uint_t>(tuple.data(), tuple_size));
        return;
    }

    const auto remaining = tuple_size - tuple_pos;
    for (auto i = atom_pos; i + remaining <= atoms.size(); ++i)
    {
        tuple[tuple_pos] = atoms[i];
        for_each_tuple<Arity>(atoms, tuple_size, i + 1, tuple_pos + 1, tuple, callback);
    }
}

template<size_t Arity, typename Callback>
void for_each_tuple(const AtomIndexList& atoms, size_t max_arity, std::array<ygg::uint_t, Arity>& tuple, Callback callback)
    requires(Arity > 0)
{
    assert(max_arity <= Arity);
    for (auto tuple_size = size_t { 1 }; tuple_size <= std::min({ Arity, max_arity, atoms.size() }); ++tuple_size)
        for_each_tuple<Arity>(atoms, tuple_size, 0, 0, tuple, callback);
}

template<size_t Arity, typename Callback>
void for_each_tuple_with_added_atoms(const AtomIndexList& added_atoms,
                                     const AtomIndexList& kept_atoms,
                                     size_t num_added,
                                     size_t num_kept,
                                     size_t added_pos,
                                     size_t added_tuple_pos,
                                     std::array<ygg::uint_t, Arity>& added_tuple,
                                     std::array<ygg::uint_t, Arity>& kept_tuple,
                                     std::array<ygg::uint_t, Arity>& tuple,
                                     Callback& callback)
    requires(Arity > 0)
{
    if (num_added > Arity || num_kept > Arity - num_added || added_tuple_pos > num_added)
        return;

    if (added_tuple_pos == num_added)
    {
        auto merge_kept = [&](std::span<const ygg::uint_t> kept)
        {
            std::ranges::merge(std::span<const ygg::uint_t>(added_tuple).first(num_added), kept, tuple.begin());
            callback(std::span<const ygg::uint_t>(tuple.data(), num_added + num_kept));
        };
        for_each_tuple<Arity>(kept_atoms, num_kept, 0, 0, kept_tuple, merge_kept);
        return;
    }

    const auto remaining = num_added - added_tuple_pos;
    for (auto i = added_pos; i + remaining <= added_atoms.size(); ++i)
    {
        added_tuple[added_tuple_pos] = added_atoms[i];
        for_each_tuple_with_added_atoms<
            Arity>(added_atoms, kept_atoms, num_added, num_kept, i + 1, added_tuple_pos + 1, added_tuple, kept_tuple, tuple, callback);
    }
}

template<size_t Arity, typename Callback>
void for_each_tuple_with_added_atoms(const AtomIndexList& added_atoms,
                                     const AtomIndexList& kept_atoms,
                                     size_t max_arity,
                                     std::array<ygg::uint_t, Arity>& added_tuple,
                                     std::array<ygg::uint_t, Arity>& kept_tuple,
                                     std::array<ygg::uint_t, Arity>& tuple,
                                     Callback callback)
    requires(Arity > 0)
{
    assert(max_arity <= Arity);
    for (auto tuple_size = size_t { 1 }; tuple_size <= std::min({ Arity, max_arity, added_atoms.size() + kept_atoms.size() }); ++tuple_size)
    {
        for (auto num_added = size_t { 1 }; num_added <= std::min(tuple_size, added_atoms.size()); ++num_added)
        {
            const auto num_kept = tuple_size - num_added;
            if (num_kept <= kept_atoms.size())
                for_each_tuple_with_added_atoms<Arity>(added_atoms, kept_atoms, num_added, num_kept, 0, 0, added_tuple, kept_tuple, tuple, callback);
        }
    }
}

template<size_t Arity>
    requires(Arity > 0)
class DynamicNoveltyTable
{
public:
    DynamicNoveltyTable() : m_storage(std::make_shared<detail::NoveltyTableStorage<Arity>>()) {}

    DynamicNoveltyTable(const DynamicNoveltyTable&) = delete;
    DynamicNoveltyTable& operator=(const DynamicNoveltyTable&) = delete;
    DynamicNoveltyTable(DynamicNoveltyTable&&) noexcept = default;
    DynamicNoveltyTable& operator=(DynamicNoveltyTable&&) noexcept = default;
    ~DynamicNoveltyTable() = default;

    [[nodiscard]] DynamicNoveltyTable make_worker() const
    {
        // Worker construction happens before search threads start; sequential IW keeps the lock-free fast path.
        m_thread_safe = true;
        return DynamicNoveltyTable(m_storage, true);
    }

    void clear()
    {
        const auto lock = lock_if_shared();
        for (auto& seen : m_storage->seen_by_arity)
            seen.clear();
    }

    void validate_max_arity(ygg::uint_t max_arity) const
    {
        if (max_arity > Arity)
            throw std::invalid_argument("DynamicNoveltyTable::validate_max_arity(...): max_arity exceeds table arity.");
    }

    bool insert(std::span<const ygg::uint_t> tuple)
    {
        assert(validate_tuple<Arity>(tuple));
        const auto lock = lock_if_shared();
        return insert_unlocked(tuple);
    }

    template<typename V>
    bool insert(const V& state, ygg::uint_t max_arity)
    {
        validate_max_arity(max_arity);

        collect_atoms(state, m_atoms);
        const auto lock = lock_if_shared();

        if (max_arity == 0)
            return insert_unlocked(std::span<const ygg::uint_t> {});

        auto novel = false;
        for_each_tuple<Arity>(m_atoms, max_arity, m_tuple, [&](std::span<const ygg::uint_t> tuple) { novel = insert_unlocked(tuple) || novel; });

        return novel;
    }

    /// Inserts the tuples of `state` that hold an atom it adds, `delta` its changes from its parent's (an atom of a
    /// changed variable is added, the others are kept): whether one is new.
    template<typename V>
    bool insert(const V& state, const StateDelta& delta, ygg::uint_t max_arity)
    {
        validate_max_arity(max_arity);

        if (max_arity == 0)
            return false;

        // The atoms of the changed variables' new values are added; the others it shares with its parent.
        const auto& repository = *state.context().task()->repository();
        m_added_atoms.clear();
        for (const auto& change : delta.fluents)
            if (change.to != formalism::FDRValue::none())
                m_added_atoms.push_back(ygg::uint_t(repository[change.variable]->atoms[change.to.value - 1].value));
        if (m_added_atoms.empty())
            return false;
        std::ranges::sort(m_added_atoms);

        // A single atom is new only where it is added: the kept ones complete larger tuples.
        m_kept_atoms.clear();
        if (max_arity > 1)
        {
            collect_atoms(state, m_atoms);
            std::ranges::set_difference(m_atoms, m_added_atoms, std::back_inserter(m_kept_atoms));
        }

        const auto lock = lock_if_shared();
        auto novel = false;
        for_each_tuple_with_added_atoms<Arity>(m_added_atoms,
                                               m_kept_atoms,
                                               max_arity,
                                               m_added_tuple,
                                               m_kept_tuple,
                                               m_tuple,
                                               [&](std::span<const ygg::uint_t> tuple) { novel = insert_unlocked(tuple) || novel; });

        return novel;
    }

private:
    explicit DynamicNoveltyTable(std::shared_ptr<detail::NoveltyTableStorage<Arity>> storage, bool thread_safe) :
        m_storage(std::move(storage)),
        m_thread_safe(thread_safe)
    {
    }

    std::unique_lock<std::mutex> lock_if_shared() const
    {
        auto lock = std::unique_lock(m_storage->mutex, std::defer_lock);
        if (m_thread_safe)
            lock.lock();
        return lock;
    }

    bool insert_unlocked(std::span<const ygg::uint_t> tuple) { return m_storage->seen_by_arity[tuple.size()].insert(rank_tuple<Arity>(tuple)).second; }

    template<typename V>
    void collect_atoms(const V& state, AtomIndexList& out)
    {
        out.clear();
        for (const auto fact : state.fluent_facts())
        {
            if (const auto atom = fact.atom())
                out.push_back(ygg::uint_t(atom->index().value));
        }

        std::ranges::sort(out);
        assert(std::ranges::adjacent_find(out) == out.end());
    }

    std::shared_ptr<detail::NoveltyTableStorage<Arity>> m_storage;
    mutable bool m_thread_safe { false };
    AtomIndexList m_atoms;
    AtomIndexList m_added_atoms;
    AtomIndexList m_kept_atoms;
    std::array<ygg::uint_t, Arity> m_added_tuple;
    std::array<ygg::uint_t, Arity> m_kept_tuple;
    std::array<ygg::uint_t, Arity> m_tuple;
};

}

#endif
