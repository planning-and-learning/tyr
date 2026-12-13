// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/states/state_symbol_repository.hpp"
#include "tyr/planning/states/timeline_builder.hpp"

#include <memory>
#include <stdexcept>
#include <utility>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/keyed_impl.hpp>
#include <yggdrasil/formalism/layer.hpp>
#include <yggdrasil/formalism/part_instantiations.hpp>
#include <yggdrasil/formalism/symbol_repository.hpp>

namespace tyr::planning
{

/// Its stores: its timelines and their networks' rows.
struct StateSymbolRepository::Impl
{
    Symbols symbols;
};

StateSymbolRepository::StateSymbolRepository(std::shared_ptr<formalism::Repository> formalism_repository) :
    NestsBase(std::move(formalism_repository)),
    m_impl(std::make_unique<Impl>()),
    m_index(ygg::next_layer())
{
}

StateSymbolRepository::~StateSymbolRepository() = default;

ActionRowKey action_key(const OpenActionChildView& open)
{
    return urd::visit_view(open.action(),
                           []<typename R>(const R& row) -> ActionRowKey
                           {
                               if constexpr (urd::Indexed<R>)
                                   return row.index();
                               else
                                   throw std::logic_error("action_key: an open action's binding is interned.");
                           });
}

void prepare_for_insert(const StateSymbolRepository& /*repository*/, urd::data<Timeline>& record)
{
    // Its fields as they promise (its frontier's lists sets).
    urd::canonicalize(record);
}

void prepare_for_insert(const StateSymbolRepository& /*repository*/, urd::data<OpenAction>& record)
{
    urd::canonicalize(record);
    record.min_duration.value = ygg::FloatTolerance<ygg::float_t>::canonicalize(record.min_duration.value);
    record.max_duration.value = ygg::FloatTolerance<ygg::float_t>::canonicalize(record.max_duration.value);
}

void prepare_for_insert(const StateSymbolRepository& /*repository*/, urd::data<EnabledEffect>& record) { urd::canonicalize(record); }

void prepare_for_insert(const StateSymbolRepository& /*repository*/, urd::data<TemporalNetworkRow>& record)
{
    for (auto& bound : record.bounds)
        bound.value = ygg::FloatTolerance<ygg::float_t>::canonicalize(bound.value);
}

auto StateSymbolRepository::own_parts() const -> OwnParts<false> { return { { *this, m_impl->symbols } }; }

auto StateSymbolRepository::own_parts() -> OwnParts<true> { return { { *this, m_impl->symbols } }; }

}

YGG_FORMALISM_PART(, tyr::planning::StateSymbolRepository, 0, 4)
