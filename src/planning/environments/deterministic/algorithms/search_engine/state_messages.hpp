// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_STATE_MESSAGES_HPP_
#define TYR_SRC_PLANNING_ENVIRONMENTS_DETERMINISTIC_ALGORITHMS_SEARCH_ENGINE_STATE_MESSAGES_HPP_

#include "mpi_transport.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/tasks/task.hpp"

#include <algorithm>
#include <boost/hash2/xxhash.hpp>
#include <cstring>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>

/// A state as distributed search sends it (the paper's messages): a ground state by its facts (variable, value) with a
/// value, and its numeric values (function term, value); a lifted state by its atoms (predicate, objects), since each
/// process numbers its lifted atoms as it meets them. Derived atoms are not sent: the receiver evaluates them.
namespace tyr::planning::detail
{

/// A ground fluent atom by its predicate and objects.
template<typename AtomView>
void encode_atom(Bytes& bytes, AtomView atom)
{
    const auto row = atom.row();
    append_bytes(bytes, static_cast<ygg::uint_t>(row.relation().index().value));
    append_bytes(bytes, static_cast<ygg::uint_t>(std::ranges::size(row.values())));
    for (const auto value : row.values())
        append_bytes(bytes, static_cast<ygg::uint_t>(value));
}

/// The fact of the atom an encoding describes, interned in `task`'s repository through `builder`.
template<TaskKind Kind>
auto decode_atom_fact(std::span<const std::byte>& bytes, const Task<Kind>& task, formalism::Builder& builder)
{
    auto& atoms = *task.repository();
    auto row = formalism::checkout<ygg::Row<formalism::Predicate<formalism::FluentTag>>>(builder);
    row->relation = urd::index<formalism::Predicate<formalism::FluentTag>>(read_bytes<ygg::uint_t>(bytes));
    const auto arity = read_bytes<ygg::uint_t>(bytes);
    for (ygg::uint_t j = 0; j < arity; ++j)
        row->values.push_back(read_bytes<ygg::uint_t>(bytes));
    auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::FluentTag>>(builder);
    atom->row = atoms.insert(*row, builder).first.index();
    return task.fdr_context()->fact(atoms.insert(*atom, builder).first);
}

template<TaskKind Kind, typename V>
void encode_state(Bytes& bytes, const V& state)
{
    const auto count_offset = bytes.size();
    append_bytes(bytes, ygg::uint_t { 0 });
    auto count = ygg::uint_t { 0 };
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        for (const auto fact : state.fluent_fact_index_values())
        {
            append_bytes(bytes, static_cast<ygg::uint_t>(fact.variable.value));
            append_bytes(bytes, static_cast<ygg::uint_t>(fact.value.value));
            ++count;
        }
    }
    else
    {
        for (const auto atom : state.template atoms<formalism::FluentTag>())
        {
            encode_atom(bytes, atom);
            ++count;
        }
    }
    std::memcpy(std::to_address(bytes.begin() + static_cast<std::ptrdiff_t>(count_offset)), &count, sizeof(count));

    const auto numeric_offset = bytes.size();
    append_bytes(bytes, ygg::uint_t { 0 });
    auto num_numeric = ygg::uint_t { 0 };
    for (const auto& [fterm, value] : state.template fterm_index_values<formalism::FluentTag>())
    {
        // ponytail: a lifted task numbers its function terms per process too; key them like atoms if needed.
        if constexpr (!std::same_as<Kind, GroundTag>)
            throw std::invalid_argument("Distributed search takes no lifted task with numeric fluents.");
        append_bytes(bytes, static_cast<ygg::uint_t>(fterm.value));
        append_bytes(bytes, value);
        ++num_numeric;
    }
    std::memcpy(std::to_address(bytes.begin() + static_cast<std::ptrdiff_t>(numeric_offset)), &num_numeric, sizeof(num_numeric));
}

/// Sets the state an encoding describes in `state`, a builder of `repository`; a lifted state's atoms are interned in
/// the task's repository through `builder`.
template<TaskKind Kind>
void decode_state(std::span<const std::byte>& bytes, StateBuilder<Kind>& state, const StateRepository<Kind>& repository, formalism::Builder& builder)
{
    const auto count = read_bytes<ygg::uint_t>(bytes);
    for (ygg::uint_t i = 0; i < count; ++i)
    {
        if constexpr (std::same_as<Kind, GroundTag>)
        {
            const auto variable = read_bytes<ygg::uint_t>(bytes);
            const auto value = read_bytes<ygg::uint_t>(bytes);
            state.set(urd::index<formalism::FDRVariable<formalism::FluentTag>>(variable), formalism::FDRValue(value));
        }
        else
            state.set(decode_atom_fact(bytes, *repository.task(), builder));
    }
    const auto num_numeric = read_bytes<ygg::uint_t>(bytes);
    for (ygg::uint_t i = 0; i < num_numeric; ++i)
    {
        const auto fterm = read_bytes<ygg::uint_t>(bytes);
        state.set(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>(fterm), read_bytes<ygg::float_t>(bytes));
    }
}

/// A delta's added values (a changed variable's new value, not none), which is what pruning reads (IW's novelty): a
/// ground one by its (variable, value), a lifted one by its atom.
template<TaskKind Kind>
void encode_delta(Bytes& bytes, const StateDelta& delta, const Task<Kind>& task)
{
    const auto count_offset = bytes.size();
    append_bytes(bytes, ygg::uint_t { 0 });
    auto count = ygg::uint_t { 0 };
    const auto& repository = *task.repository();
    for (const auto& change : delta.fluents)
    {
        if (change.to == formalism::FDRValue::none())
            continue;
        if constexpr (std::same_as<Kind, GroundTag>)
        {
            append_bytes(bytes, static_cast<ygg::uint_t>(change.variable.value));
            append_bytes(bytes, static_cast<ygg::uint_t>(change.to.value));
        }
        else
            encode_atom(bytes, urd::resolve(repository[change.variable]->atoms[change.to.value - 1], repository));
        ++count;
    }
    std::memcpy(std::to_address(bytes.begin() + static_cast<std::ptrdiff_t>(count_offset)), &count, sizeof(count));
}

/// The delta an encoding describes, in this process's numbering: only its added values (from is none).
template<TaskKind Kind>
void decode_delta(std::span<const std::byte>& bytes, StateDelta& delta, const Task<Kind>& task, formalism::Builder& builder)
{
    delta.clear();
    const auto count = read_bytes<ygg::uint_t>(bytes);
    for (ygg::uint_t i = 0; i < count; ++i)
    {
        if constexpr (std::same_as<Kind, GroundTag>)
        {
            const auto variable = read_bytes<ygg::uint_t>(bytes);
            const auto value = read_bytes<ygg::uint_t>(bytes);
            delta.fluents.push_back(
                { urd::index<formalism::FDRVariable<formalism::FluentTag>>(variable), formalism::FDRValue::none(), formalism::FDRValue(value) });
        }
        else
        {
            const auto fact = decode_atom_fact(bytes, task, builder);
            delta.fluents.push_back({ fact.variable().index(), formalism::FDRValue::none(), fact.value() });
        }
    }
    std::ranges::sort(delta.fluents, {}, &StateDelta::FluentChange::variable);
}

/// A lifted state's hash by its atoms' predicates and objects (the same in every process), independent of their order.
template<typename V>
ygg::hash_t lifted_state_hash(const V& state, uint64_t seed)
{
    auto result = static_cast<ygg::hash_t>(seed);
    for (const auto atom : state.template atoms<formalism::FluentTag>())
    {
        const auto row = atom.row();
        auto atom_hash = boost::hash2::xxhash_64(seed);
        const auto predicate = static_cast<ygg::uint_t>(row.relation().index().value);
        atom_hash.update(&predicate, sizeof(predicate));
        for (const auto value : row.values())
        {
            const auto object = static_cast<ygg::uint_t>(value);
            atom_hash.update(&object, sizeof(object));
        }
        result += atom_hash.result();
    }
    return boost::hash2::xxhash_64(result).result();
}

/// What the messages refer to by index, one line each, in index order: a ground task's fluent FDR variables (their atoms)
/// and fluent function terms, a lifted task's fluent predicates and objects. Processes agree on it, or their messages
/// mean different states.
template<TaskKind Kind>
urd::Store<urd::sequence<std::string>> message_vocabulary(const Task<Kind>& task)
{
    auto lines = urd::Store<urd::sequence<std::string>> {};
    const auto view = task.task();
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        for (const auto variable : view.fluent_variables())
            lines.push_back(fmt::format("v{} {}", variable.index().value, fmt::join(variable.atoms(), "|")));
        for (const auto value : view.fluent_fterm_values())
            lines.push_back(fmt::format("f{} {}", value.fterm().index().value, value.fterm()));
    }
    else
    {
        for (const auto predicate : view.domain().fluent_predicates())
            lines.push_back(fmt::format("p{} {}", predicate.index().value, predicate));
        for (const auto object : view.domain().constants())
            lines.push_back(fmt::format("o{} {}", object.index().value, object));
        for (const auto object : view.objects())
            lines.push_back(fmt::format("o{} {}", object.index().value, object));
    }
    return lines;
}

/// The message vocabulary's hash.
template<TaskKind Kind>
uint64_t message_fingerprint(const Task<Kind>& task)
{
    auto hash = boost::hash2::xxhash_64();
    for (const auto& line : message_vocabulary(task))
    {
        hash.update(line.data(), line.size());
        hash.update("\n", 1);
    }
    return hash.result();
}

}

#endif
