// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/storages/policies/numeric.hpp"

#include "tyr/planning/states/storages/numeric_storage_builder.hpp"
#include "tyr/planning/states/storages/numeric_storage_data.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/successor_hint.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/states/unextended_state_data.hpp"

#include <urd/elements/equal_to.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace tyr::planning
{

template<TaskKind Kind, typename Tag, bool ThreadSafe>
StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::StateComponentRepository(Context& ctx, StorageScratch& scratch) :
    m_float_vectors(&ctx.float_vectors),
    m_scratch(&scratch)
{
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    const auto [handle, inserted] = m_float_vectors->insert(unpacked.values);
    return { Key(handle), inserted };
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
bool StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::writes_to_parent(const Unpacked& unpacked, const SuccessorHint<Kind>& hint) const
{
    // Value vectors grow with the highest function term set, so a successor may be longer than its parent,
    // and a write delta cannot grow a stored vector.
    const auto& values = unpacked.values;
    if (values.size() != m_float_vectors->row_size(hint.parent->numeric_storage.value))
        return false;

    m_scratch->float_writes.clear();
    for (const auto& change : hint.delta->numerics)
    {
        const auto position = change.fterm.value;
        m_scratch->float_writes.push_back(urd::Write<ygg::float_t> { position, values[position] });
    }
    return true;
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::insert_built(const Unpacked& unpacked, const SuccessorHint<Kind>& hint)
    -> std::pair<Key, bool>
{
    if (!writes_to_parent(unpacked, hint))
        return insert_built(unpacked);
    const auto [handle, inserted] = m_float_vectors->insert(hint.parent->numeric_storage.value, m_scratch->float_writes);
    return { Key(handle), inserted };
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::find_built(const Unpacked& unpacked) const -> Key
{ return Key(m_float_vectors->find(unpacked.values)); }

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::find_built(const Unpacked& unpacked, const SuccessorHint<Kind>& hint) const -> Key
{
    if (!writes_to_parent(unpacked, hint))
        return find_built(unpacked);
    return Key(m_float_vectors->find(hint.parent->numeric_storage.value, m_scratch->float_writes));
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
void StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::unpack(const Handle& packed, Unpacked& unpacked) const
{
    unpacked.values.resize(m_float_vectors->row_size(packed));
    m_float_vectors->copy(packed, unpacked.values);
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
urd::Sequence<ygg::float_t> StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::unpack(Key key) const
{
    auto values = urd::Sequence<ygg::float_t>(m_float_vectors->row_size(key.value));
    m_float_vectors->copy(key.value, values);
    return values;
}

template class StateComponentRepository<NumericStorage<GroundTag>, StateStoragePolicy<GroundTag>, true>;
template class StateComponentRepository<NumericStorage<LiftedTag>, StateStoragePolicy<LiftedTag>, true>;

}
