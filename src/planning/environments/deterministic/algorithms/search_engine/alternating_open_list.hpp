// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_ALTERNATING_OPEN_LIST_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_ALTERNATING_OPEN_LIST_HPP_

#include "priority_open_list.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>

namespace tyr::planning::detail
{

/// A preferred and a standard open list. They alternate: m_weights[i] entries popped from
/// list i before switching.
template<OpenListEntryConcept Entry>
class AlternatingOpenList
{
public:
    [[nodiscard]] bool empty() const { return m_lists[preferred_list].empty() && m_lists[standard_list].empty(); }

    void push(const Entry& entry, bool is_preferred) { m_lists[is_preferred ? preferred_list : standard_list].push(entry); }

    Entry pop()
    {
        m_weights[preferred_list] += m_pending_boost.exchange(0, std::memory_order_relaxed);
        if (m_lists[m_current].empty() || m_num_current_pops >= m_weights[m_current])
        {
            if (!m_lists[1 - m_current].empty())
                m_current = 1 - m_current;
            m_num_current_pops = 0;
        }
        ++m_num_current_pops;
        m_weights[preferred_list] = std::max(m_weights[preferred_list] - 1, size_t { 1 });
        return m_lists[m_current].pop();
    }

    /// Any worker can call it while another one owns the list: the weight is updated at the next pop.
    void boost_preferred(size_t boost) noexcept { m_pending_boost.fetch_add(boost, std::memory_order_relaxed); }

private:
    static constexpr size_t preferred_list = 0;
    static constexpr size_t standard_list = 1;

    std::array<PriorityOpenList<Entry>, 2> m_lists;
    std::array<size_t, 2> m_weights { 1, 1 };
    size_t m_current { preferred_list };
    size_t m_num_current_pops { 0 };
    std::atomic<size_t> m_pending_boost { 0 };
};

}

#endif
