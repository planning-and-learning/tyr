// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_GROUNDING_CONTEXT_HPP_
#define TYR_FORMALISM_GROUNDING_CONTEXT_HPP_

#include "tyr/formalism/declarations.hpp"

#include <cassert>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/store.hpp>

namespace tyr::formalism
{

/// Where grounding writes: a builder B and a destination repository R, and the objects bound to the parameters
/// (binding()). The objects are the caller's and outlive the context. (Copying is urd::copy.)
template<typename B, typename R>
class GroundingContext
{
public:
    GroundingContext(B& builder, R& destination) noexcept : m_builder(&builder), m_destination(&destination) {}

    GroundingContext(B& builder, R& destination, urd::Store<urd::sequence<urd::index<Object>>, urd::flat>& binding) noexcept :
        m_builder(&builder),
        m_destination(&destination),
        m_binding(&binding)
    {
    }

    [[nodiscard]] B& builder() const noexcept { return *m_builder; }

    [[nodiscard]] R& destination() const noexcept { return *m_destination; }

    [[nodiscard]] urd::Store<urd::sequence<urd::index<Object>>, urd::flat>& binding() const noexcept
    {
        assert(m_binding && "GroundingContext: grounding needs a binding.");
        return *m_binding;
    }

private:
    B* m_builder;
    R* m_destination;
    urd::Store<urd::sequence<urd::index<Object>>, urd::flat>* m_binding = nullptr;
};

}

#endif
