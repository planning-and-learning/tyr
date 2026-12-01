// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/state_symbol_repository.hpp"

#include <memory>
#include <yggdrasil/core/config.hpp>
#include <utility>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/keyed_impl.hpp>
#include <yggdrasil/formalism/part_instantiations.hpp>
#include <yggdrasil/formalism/symbol_repository.hpp>

namespace tyr::planning
{

/// Its stores: its timelines and monitors.
struct StateSymbolRepository::Impl
{
    Symbols symbols;
};

StateSymbolRepository::StateSymbolRepository(std::shared_ptr<const formalism::Repository> formalism_repository) :
    NestsBase(std::move(formalism_repository)),
    m_impl(std::make_unique<Impl>()),
    m_index(ygg::next_layer())
{
}

StateSymbolRepository::~StateSymbolRepository() = default;

void prepare_for_insert(const StateSymbolRepository& /*repository*/, urd::data<Timeline>& record)
{
    const auto canonical = [](ygg::float_t value) { return ygg::FloatTolerance<ygg::float_t>::canonicalize(value); };
    for (auto& bound : record.network.bounds)
        bound.value = canonical(bound.value);
    for (auto& open : record.open)
    {
        open.min_duration.value = canonical(open.min_duration.value);
        open.max_duration.value = canonical(open.max_duration.value);
    }
    for (auto& node : record.nodes)
        if (auto* number = cista::get_if<SymbolicNumber>(node); number != nullptr)
            number->value = canonical(number->value);
}

void prepare_for_insert(const StateSymbolRepository& /*repository*/, urd::data<Monitors>& /*record*/) {}

void prepare_for_insert(const StateSymbolRepository& /*repository*/, urd::data<SymbolicScope>& /*record*/) {}

void prepare_for_insert(const StateSymbolRepository& /*repository*/, urd::data<SymbolicCases>& /*record*/) {}

void prepare_for_insert(const StateSymbolRepository& /*repository*/, urd::data<ScheduleRecorder>& /*record*/) {}

auto StateSymbolRepository::own_parts() const -> OwnParts<false> { return { { *this, m_impl->symbols } }; }

auto StateSymbolRepository::own_parts() -> OwnParts<true> { return { { *this, m_impl->symbols } }; }

}

YGG_FORMALISM_PART(, tyr::planning::StateSymbolRepository, 0, 5)
