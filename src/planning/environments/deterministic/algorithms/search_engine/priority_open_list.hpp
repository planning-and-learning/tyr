// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PRIORITY_OPEN_LIST_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_PRIORITY_OPEN_LIST_HPP_

#include <concepts>
#include <cstddef>
#include <urd/repr/queues/queue.hpp>
#include <urd/store.hpp>

namespace tyr::planning::detail
{

/// An entry of an open list: the entry with the smallest key is popped first.
template<typename T>
concept OpenListEntryConcept = std::copyable<T> && requires(const T& entry) {
    { entry.key() } -> std::totally_ordered;
};

template<OpenListEntryConcept Entry>
class PriorityOpenList
{
public:
    [[nodiscard]] bool empty() const noexcept { return m_queue.empty(); }

    [[nodiscard]] size_t size() const noexcept { return m_queue.size(); }

    [[nodiscard]] const Entry& top() const { return m_queue.top(); }

    void push(const Entry& entry) { m_queue.push(entry); }

    Entry pop()
    {
        const auto entry = m_queue.top();
        m_queue.pop();
        return entry;
    }

private:
    urd::Store<urd::queue<Entry>, urd::by_priority, urd::order_by<urd::by<&Entry::key>>> m_queue;
};

}

#endif
