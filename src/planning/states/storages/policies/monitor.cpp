// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/storages/policies/monitor.hpp"

#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/storages/monitor_parts.hpp"
#include "tyr/planning/states/storages/monitor_storage_data.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"

#include <cstdint>
#include <span>

namespace tyr::planning
{

template<TaskKind Kind, typename Tag, bool ThreadSafe>
StateComponentRepository<MonitorStorage<Kind>, Tag, ThreadSafe>::StateComponentRepository(Context& ctx) :
    m_monitors(&ctx.monitors),
    m_empty(m_monitors->insert(urd::Store<urd::sequence<std::uint64_t>> {}).first)
{
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<MonitorStorage<Kind>, Tag, ThreadSafe>::packed(const Unpacked& unpacked) const -> const MonitorWords&
{
    m_words.words.clear();
    pack_monitors(unpacked.parts, m_words.words);
    return m_words;
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<MonitorStorage<Kind>, Tag, ThreadSafe>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    if (unpacked.parts.empty())
        return { Key(m_empty), false };
    const auto [handle, inserted] = m_monitors->insert(packed(unpacked).words);
    return { Key(handle), inserted };
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<MonitorStorage<Kind>, Tag, ThreadSafe>::find_built(const Unpacked& unpacked) const -> std::optional<Key>
{
    if (unpacked.parts.empty())
        return Key(m_empty);
    return found_key<MonitorStorage<Kind>>(m_monitors->find(packed(unpacked).words));
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
void StateComponentRepository<MonitorStorage<Kind>, Tag, ThreadSafe>::unpack(const Handle& packed, Unpacked& unpacked) const
{
    if (packed == m_empty)
    {
        unpacked.parts.clear();
        return;
    }
    m_words.words.resize(m_monitors->row_size(packed));
    m_monitors->copy(packed, m_words.words);
    unpack_monitors(m_words, unpacked.parts);
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
MonitorParts StateComponentRepository<MonitorStorage<Kind>, Tag, ThreadSafe>::unpack(Key key) const
{
    auto words = MonitorWords();
    words.words.resize(m_monitors->row_size(key.value));
    m_monitors->copy(key.value, words.words);
    auto parts = MonitorParts();
    unpack_monitors(words, parts);
    return parts;
}

template class StateComponentRepository<MonitorStorage<GroundTag>, StateStoragePolicyTag, true>;
template class StateComponentRepository<MonitorStorage<LiftedTag>, StateStoragePolicyTag, true>;

}
