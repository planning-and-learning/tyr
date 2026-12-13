// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STATE_SYMBOL_REPOSITORY_HPP_
#define TYR_PLANNING_STATES_STATE_SYMBOL_REPOSITORY_HPP_

#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/temporal_network_row_builder.hpp"
#include "tyr/planning/states/temporal_network_row_data.hpp"
#include "tyr/planning/states/temporal_network_row_view.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/states/timeline_data.hpp"
#include "tyr/planning/states/timeline_view.hpp"

#include <boost/mp11.hpp>
#include <cstddef>
#include <memory>
#include <tuple>
#include <type_traits>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/builder.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/keyed.hpp>
#include <yggdrasil/formalism/layer.hpp>
#include <yggdrasil/formalism/nested.hpp>
#include <yggdrasil/formalism/part_instantiations.hpp>

namespace tyr::planning
{

/// The kinds of record a state symbol repository holds: what a state holds besides its storages (its timeline, its
/// timeline's open actions and their enabled timed effects, and its timeline's network's rows).
using StateSymbolTypes = boost::mp11::mp_list<Timeline, OpenAction, EnabledEffect, TemporalNetworkRow>;

/// The timelines of a state repository's states, over its task's formalism repository (nested: a label's action binding
/// built of its own is interned there with it),
/// through which an open action's binding is read. Nested in the state repository, shared by its workers (its stores
/// are thread-safe): a state builder builds its timeline in this context (urd::child_context), and they are
/// interned here with the state, so that states with equal timelines share one record. A keyed repository
/// (ygg::formalism::KeyedRepository): its records are read, viewed, found and inserted by the keyed members.
class StateSymbolRepository :
    public ygg::formalism::KeyedRepository<StateSymbolRepository>,
    public ygg::formalism::Nests<StateSymbolRepository, ygg::formalism::Nested<formalism::Repository>>
{
    using NestsBase = ygg::formalism::Nests<StateSymbolRepository, ygg::formalism::Nested<formalism::Repository>>;

    /// Its stores: defined in state_symbol_repository.cpp, so that no other source completes one.
    struct Impl;

    std::unique_ptr<Impl> m_impl;
    std::size_t m_index;

public:
    using SymbolTypes = StateSymbolTypes;
    /// Its stores, thread-safe: the workers of its state repository share them.
    using Symbols = ygg::formalism::SymbolStores<true, Timeline, OpenAction, EnabledEffect, TemporalNetworkRow>;
    /// The keys it resolves itself: its records'.
    using KeyTypes = boost::mp11::mp_transform<urd::key, StateSymbolTypes>;

    using PartStores = boost::mp11::mp_list<Symbols>;
    using PartKeys = boost::mp11::mp_list<KeyTypes>;

    /// Part P of its own, read (Writable false) or written into.
    template<bool Writable, std::size_t P>
    using Part = ygg::formalism::HeldPart<std::conditional_t<Writable, StateSymbolRepository, const StateSymbolRepository>, P>;

    template<bool Writable>
    using OwnParts = std::tuple<Part<Writable, 0>>;

    /// Over the formalism repository its open actions' bindings are read through. Numbered by ygg::next_layer().
    explicit StateSymbolRepository(std::shared_ptr<formalism::Repository> formalism_repository);
    ~StateSymbolRepository();
    StateSymbolRepository(const StateSymbolRepository&) = delete;
    StateSymbolRepository& operator=(const StateSymbolRepository&) = delete;
    StateSymbolRepository(StateSymbolRepository&&) = delete;
    StateSymbolRepository& operator=(StateSymbolRepository&&) = delete;

    /// No layer below it.
    [[nodiscard]] const StateSymbolRepository* parent() const noexcept { return nullptr; }

    /// The repository's number, as urd's views ask of a context.
    [[nodiscard]] std::size_t layer() const noexcept { return m_index; }

    using KeyedRepository::find;
    using KeyedRepository::insert;
    using KeyedRepository::view;
    using NestsBase::get;
    using NestsBase::pointer;

private:
    friend class ygg::formalism::KeyedRepository<StateSymbolRepository>;

    [[nodiscard]] OwnParts<false> own_parts() const;
    [[nodiscard]] OwnParts<true> own_parts();
};

/// A timeline made canonical before it is stored or looked up (ygg's prepare_for_insert): its fields as they promise. Its
/// order and numbering the stepper made canonical already.
void prepare_for_insert(const StateSymbolRepository& repository, urd::data<Timeline>& record);

/// An open action made canonical before it is stored or looked up: its fields as they promise (its protected variables a
/// set), then its duration bounds by the float tolerance, so that open actions equal within it are one record.
void prepare_for_insert(const StateSymbolRepository& repository, urd::data<OpenAction>& record);

/// An enabled timed effect made canonical before it is stored or looked up: its fields as they promise.
void prepare_for_insert(const StateSymbolRepository& repository, urd::data<EnabledEffect>& record);

/// A network's row made canonical before it is stored or looked up: each bound by the float tolerance.
void prepare_for_insert(const StateSymbolRepository& repository, urd::data<TemporalNetworkRow>& record);

}

// Its part's reads, finds and inserts instantiated once, in state_symbol_repository.cpp (brokkr's include rule I7).
YGG_FORMALISM_PART(extern, tyr::planning::StateSymbolRepository, 0, 4)

#endif
