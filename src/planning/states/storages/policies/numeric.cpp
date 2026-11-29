// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/storages/policies/numeric.hpp"

#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/storages/numeric_storage_builder.hpp"
#include "tyr/planning/states/storages/numeric_storage_data.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/states/storages/temporal_storage_builder.hpp"
#include "tyr/planning/states/successor_hint.hpp"

#include <urd/elements/equal_to.hpp>

namespace tyr::planning
{

template<TaskKind Kind, typename Tag, bool ThreadSafe>
StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::StateComponentRepository(Context& ctx) : m_float_vectors(&ctx.float_vectors)
{
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::insert_built(const Unpacked& unpacked) -> std::pair<Key, bool>
{
    const auto [handle, inserted] = m_float_vectors->insert(unpacked.values);
    return { Key(handle), inserted };
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
auto StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::insert_built(const Unpacked& unpacked, const SuccessorHint<Kind>& hint)
    -> std::pair<Key, bool>
{
    const auto parent = hint.template parent_key<NumericStorage<Kind>>().value;

    // Value vectors grow with the highest function term set, so a successor may be longer than its parent,
    // and a write delta cannot grow a stored vector.
    const auto& values = unpacked.values;
    if (values.size() != m_float_vectors->row_size(parent))
    {
        const auto [handle, inserted] = m_float_vectors->insert(values);
        return { Key(handle), inserted };
    }

    m_writes.clear();
    for (const auto& change : hint.delta->numerics)
    {
        const auto position = static_cast<ygg::uint_t>(change.fterm.value);
        m_writes.push_back(urd::Write<ygg::float_t> { position, values[position] });
    }

    const auto [handle, inserted] = m_float_vectors->insert(parent, m_writes);
    return { Key(handle), inserted };
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
void StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::unpack(const Handle& packed, Unpacked& unpacked) const
{
    unpacked.values.resize(m_float_vectors->row_size(packed));
    m_float_vectors->copy(packed, unpacked.values);
}

template<TaskKind Kind, typename Tag, bool ThreadSafe>
std::vector<ygg::float_t> StateComponentRepository<NumericStorage<Kind>, Tag, ThreadSafe>::unpack(Key key) const
{
    auto values = std::vector<ygg::float_t>(m_float_vectors->row_size(key.value));
    m_float_vectors->copy(key.value, values);
    return values;
}

template class StateComponentRepository<NumericStorage<GroundTag>, StateStoragePolicyTag, true>;
template class StateComponentRepository<NumericStorage<LiftedTag>, StateStoragePolicyTag, true>;

}
