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
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <ranges>
#include <span>
#include <string>
#include <utility>

/// A state as distributed search sends it (the paper's messages): a ground state by its facts (variable, value) with a
/// value, and its numeric values (function term, value); a lifted state by its atoms (predicate, objects), since each
/// process numbers its lifted atoms as it meets them (a lifted task with numeric fluents is rejected). Derived atoms are
/// not sent: the receiver evaluates them.
namespace tyr::planning::detail
{

/// The number of `items`, then each as `encode_item` appends it.
template<std::ranges::input_range Items, typename EncodeItem>
void encode_sequence(Bytes& bytes, Items&& items, EncodeItem encode_item)
{
    const auto count_offset = bytes.size();
    append_bytes(bytes, ygg::uint_t { 0 });
    auto count = ygg::uint_t { 0 };
    for (auto&& item : std::forward<Items>(items))
    {
        encode_item(item);
        ++count;
    }
    write_bytes(bytes, count_offset, count);
}

/// Calls `decode_item` once per item of an encoded sequence.
template<typename DecodeItem>
void decode_sequence(std::span<const std::byte>& bytes, DecodeItem decode_item)
{
    const auto count = read_bytes<ygg::uint_t>(bytes);
    for (ygg::uint_t i = 0; i < count; ++i)
        decode_item();
}

/// A ground fluent atom by its predicate and objects.
template<typename AtomView>
void encode_atom(Bytes& bytes, AtomView atom)
{
    const auto row = atom.row();
    append_bytes(bytes, static_cast<ygg::uint_t>(row.relation().index().value));
    encode_sequence(bytes, row.values(), [&](const auto value) { append_bytes(bytes, static_cast<ygg::uint_t>(value)); });
}

/// The fact of the atom an encoding describes, interned in `task`'s repository through `builder`.
template<TaskKind Kind>
auto decode_atom_fact(std::span<const std::byte>& bytes, const Task<Kind>& task, formalism::Builder& builder)
{
    auto& atoms = *task.repository();
    auto row = formalism::checkout<ygg::Row<formalism::Predicate<formalism::FluentTag>>>(builder);
    row->relation = urd::index<formalism::Predicate<formalism::FluentTag>>(read_bytes<ygg::uint_t>(bytes));
    decode_sequence(bytes, [&] { row->values.push_back(read_bytes<ygg::uint_t>(bytes)); });
    auto atom = formalism::checkout<formalism::Atom<GroundTag, formalism::FluentTag>>(builder);
    atom->row = atoms.insert(*row, builder).first.index();
    return task.fdr_context()->fact(atoms.insert(*atom, builder).first);
}

/// A ground fact by its variable and value.
inline void encode_fact(Bytes& bytes, urd::index<formalism::FDRVariable<formalism::FluentTag>> variable, formalism::FDRValue value)
{
    append_bytes(bytes, static_cast<ygg::uint_t>(variable.value));
    append_bytes(bytes, static_cast<ygg::uint_t>(value.value));
}

inline std::pair<urd::index<formalism::FDRVariable<formalism::FluentTag>>, formalism::FDRValue> decode_fact(std::span<const std::byte>& bytes)
{
    const auto variable = read_bytes<ygg::uint_t>(bytes);
    return { urd::index<formalism::FDRVariable<formalism::FluentTag>>(variable), formalism::FDRValue(read_bytes<ygg::uint_t>(bytes)) };
}

template<TaskKind Kind, typename V>
void encode_state(Bytes& bytes, const V& state)
{
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        encode_sequence(bytes, state.fluent_fact_index_values(), [&](const auto& fact) { encode_fact(bytes, fact.variable, fact.value); });
        encode_sequence(bytes,
                        state.template fterm_index_values<formalism::FluentTag>(),
                        [&](const auto& fterm_value)
                        {
                            const auto& [fterm, value] = fterm_value;
                            append_bytes(bytes, static_cast<ygg::uint_t>(fterm.value));
                            append_bytes(bytes, value);
                        });
    }
    else
        encode_sequence(bytes, state.template atoms<formalism::FluentTag>(), [&](const auto atom) { encode_atom(bytes, atom); });
}

/// Sets the state an encoding describes in `state`, a builder of `repository`; a lifted state's atoms are interned in
/// the task's repository through `builder`.
template<TaskKind Kind>
void decode_state(std::span<const std::byte>& bytes, StateBuilder<Kind>& state, const StateRepository<Kind>& repository, formalism::Builder& builder)
{
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        decode_sequence(bytes,
                        [&]
                        {
                            const auto [variable, value] = decode_fact(bytes);
                            state.set(variable, value);
                        });
        decode_sequence(bytes,
                        [&]
                        {
                            const auto fterm = read_bytes<ygg::uint_t>(bytes);
                            state.set(urd::index<formalism::FunctionTerm<GroundTag, formalism::FluentTag>>(fterm), read_bytes<ygg::float_t>(bytes));
                        });
    }
    else
        decode_sequence(bytes, [&] { state.set(decode_atom_fact(bytes, *repository.task(), builder)); });
}

/// A delta's added values (a changed variable's new value, not none), which is what pruning reads (IW's novelty): a
/// ground one by its (variable, value), a lifted one by its atom.
template<TaskKind Kind>
void encode_delta(Bytes& bytes, const StateDelta& delta, const Task<Kind>& task)
{
    const auto& repository = *task.repository();
    encode_sequence(bytes,
                    delta.fluents | std::views::filter([](const auto& change) { return change.to != formalism::FDRValue::none(); }),
                    [&](const auto& change)
                    {
                        if constexpr (std::same_as<Kind, GroundTag>)
                            encode_fact(bytes, change.variable, change.to);
                        else
                            encode_atom(bytes, urd::resolve(repository[change.variable]->atoms[change.to.value - 1], repository));
                    });
}

/// The delta an encoding describes, in this process's numbering: only its added values (from is none).
template<TaskKind Kind>
void decode_delta(std::span<const std::byte>& bytes, StateDelta& delta, const Task<Kind>& task, formalism::Builder& builder)
{
    delta.clear();
    decode_sequence(bytes,
                    [&]
                    {
                        if constexpr (std::same_as<Kind, GroundTag>)
                        {
                            const auto [variable, value] = decode_fact(bytes);
                            delta.fluents.push_back({ variable, formalism::FDRValue::none(), value });
                        }
                        else
                        {
                            const auto fact = decode_atom_fact(bytes, task, builder);
                            delta.fluents.push_back({ fact.variable().index(), formalism::FDRValue::none(), fact.value() });
                        }
                    });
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
