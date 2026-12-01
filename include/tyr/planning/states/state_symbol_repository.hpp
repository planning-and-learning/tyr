// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STATE_SYMBOL_REPOSITORY_HPP_
#define TYR_PLANNING_STATES_STATE_SYMBOL_REPOSITORY_HPP_

#include "tyr/formalism/repository.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/monitors_builder.hpp"
#include "tyr/planning/states/monitors_data.hpp"
#include "tyr/planning/states/monitors_view.hpp"
#include "tyr/planning/states/timeline_builder.hpp"
#include "tyr/planning/states/timeline_data.hpp"
#include "tyr/planning/states/timeline_view.hpp"
#include "tyr/planning/successors/schedule_recorder_builder.hpp"
#include "tyr/planning/successors/schedule_recorder_data.hpp"
#include "tyr/planning/successors/schedule_recorder_view.hpp"
#include "tyr/planning/successors/symbolic_cases_builder.hpp"
#include "tyr/planning/successors/symbolic_cases_data.hpp"
#include "tyr/planning/successors/symbolic_cases_view.hpp"
#include "tyr/planning/successors/symbolic_scope_builder.hpp"
#include "tyr/planning/successors/symbolic_scope_data.hpp"
#include "tyr/planning/successors/symbolic_scope_view.hpp"

#include <boost/mp11.hpp>
#include <cstddef>
#include <memory>
#include <tuple>
#include <type_traits>
#include <urd/elements/index.hpp>
#include <yggdrasil/formalism/builder.hpp>
#include <yggdrasil/formalism/declarations.hpp>
#include <yggdrasil/formalism/keyed.hpp>
#include <yggdrasil/formalism/nested.hpp>
#include <yggdrasil/formalism/part_instantiations.hpp>

namespace tyr::planning
{

/// The kinds of record a state symbol repository holds: what a state holds that does not depend on its task's kind.
using StateSymbolTypes = boost::mp11::mp_list<Timeline, Monitors, SymbolicScope, SymbolicCases, ScheduleRecorder>;

/// The timelines and monitors of a state repository's states, over its task's formalism repository (nested, read only),
/// through which an open action's binding is read. Nested in the state repository, shared by its workers (its stores
/// are thread-safe): a state builder builds its timeline and monitors in this context (urd::child_context), and they are
/// interned here with the state, so that states with equal timelines share one record. A keyed repository
/// (ygg::formalism::KeyedRepository): its records are read, viewed, found and inserted by the keyed members.
class StateSymbolRepository :
    public ygg::formalism::KeyedRepository<StateSymbolRepository>,
    public ygg::formalism::Nests<StateSymbolRepository, ygg::formalism::Nested<const formalism::Repository>>
{
    using NestsBase = ygg::formalism::Nests<StateSymbolRepository, ygg::formalism::Nested<const formalism::Repository>>;

    /// Its stores: defined in state_symbol_repository.cpp, so that no other source completes one.
    struct Impl;

    std::unique_ptr<Impl> m_impl;
    std::size_t m_index;

public:
    using SymbolTypes = StateSymbolTypes;
    /// Its stores, thread-safe: the workers of its state repository share them.
    using Symbols = ygg::formalism::SymbolStores<true, Timeline, Monitors, SymbolicScope, SymbolicCases, ScheduleRecorder>;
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
    explicit StateSymbolRepository(std::shared_ptr<const formalism::Repository> formalism_repository);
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
    using NestsBase::get_ptr;

private:
    friend class ygg::formalism::KeyedRepository<StateSymbolRepository>;

    [[nodiscard]] OwnParts<false> own_parts() const;
    [[nodiscard]] OwnParts<true> own_parts();
};

/// A timeline made canonical before it is stored or looked up (ygg's prepare_for_insert): each number by the float
/// tolerance (its network's distances, its open actions' duration bounds, the numbers of its expressions), so that
/// timelines equal within it are one record. Its order and numbering the stepper made canonical already.
void prepare_for_insert(const StateSymbolRepository& repository, urd::data<Timeline>& record);

/// Monitors hold no number: nothing to make canonical.
void prepare_for_insert(const StateSymbolRepository& repository, urd::data<Monitors>& record);
/// A symbolic scope is never interned: nothing to make canonical.
void prepare_for_insert(const StateSymbolRepository& repository, urd::data<SymbolicScope>& record);
void prepare_for_insert(const StateSymbolRepository& repository, urd::data<SymbolicCases>& record);
void prepare_for_insert(const StateSymbolRepository& repository, urd::data<ScheduleRecorder>& record);

}

// Its part's reads, finds and inserts instantiated once, in state_symbol_repository.cpp (brokkr's include rule I7).
YGG_FORMALISM_PART(extern, tyr::planning::StateSymbolRepository, 0, 5)

#endif
