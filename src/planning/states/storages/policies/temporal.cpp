// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/storages/policies/temporal.hpp"

#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"
#include "tyr/planning/states/storages/temporal_storage_data.hpp"

#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <span>

namespace tyr::planning
{

void unpack_temporal(const TemporalWords& packed, TemporalParts& parts)
{
    parts.clear();
    if (packed.words.empty())
        return;
    auto reader = WordReader { std::span<const std::uint64_t>(packed.words.data(), packed.words.size()) };
    unpack_words(reader, parts);
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
StateComponentRepository<TemporalStorage<Kind>, Tag, ThreadSafe>::StateComponentRepository(Context& ctx) :
    m_temporals(&ctx.temporals),
    m_empty(m_temporals->insert(urd::Store<urd::sequence<std::uint64_t>> {}).first)
{
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<TemporalStorage<Kind>, Tag, ThreadSafe>::packed(const Unpacked& unpacked) const -> const TemporalWords&
{
    m_words.words.clear();
    pack_temporal(unpacked.parts, m_words.words);
    return m_words;
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<TemporalStorage<Kind>, Tag, ThreadSafe>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    if (unpacked.parts.empty())
        return { Key(m_empty), false };
    const auto [handle, inserted] = m_temporals->insert(packed(unpacked).words);
    return { Key(handle), inserted };
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<TemporalStorage<Kind>, Tag, ThreadSafe>::find_built(const Unpacked& unpacked) const -> std::optional<Key>
{
    if (unpacked.parts.empty())
        return Key(m_empty);
    return found_key<TemporalStorage<Kind>>(m_temporals->find(packed(unpacked).words));
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
void StateComponentRepository<TemporalStorage<Kind>, Tag, ThreadSafe>::unpack(const Handle& packed, Unpacked& unpacked) const
{
    if (packed == m_empty)
    {
        unpacked.parts.clear();
        return;
    }
    m_words.words.resize(m_temporals->row_size(packed));
    m_temporals->copy(packed, m_words.words);
    unpack_temporal(m_words, unpacked.parts);
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
TemporalParts StateComponentRepository<TemporalStorage<Kind>, Tag, ThreadSafe>::unpack(Key key) const
{
    auto words = TemporalWords();
    words.words.resize(m_temporals->row_size(key.value));
    m_temporals->copy(key.value, words.words);
    auto parts = TemporalParts();
    unpack_temporal(words, parts);
    return parts;
}

template class StateComponentRepository<TemporalStorage<GroundTag>, StateStoragePolicyTag, true>;
template class StateComponentRepository<TemporalStorage<LiftedTag>, StateStoragePolicyTag, true>;

}
