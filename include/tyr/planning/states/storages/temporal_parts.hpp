// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_TEMPORAL_PARTS_HPP_
#define TYR_PLANNING_STATES_STORAGES_TEMPORAL_PARTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/storages/frontier.hpp"
#include "tyr/planning/states/storages/temporal_network.hpp"
#include "tyr/planning/states/storages/words.hpp"

#include <bit>
#include <utility>
#include <algorithm>
#include <variant>
#include <concepts>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <urd/format.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>
#include <yggdrasil/formalism/declarations.hpp>

namespace tyr::planning
{

/// The key of an action binding (a row of its action).
using ActionRowKey = urd::key<formalism::ActionVariant<LiftedTag>, ygg::Row<formalism::ActionVariant<LiftedTag>>>;

/// A durative action started and not ended: its binding, the timepoint of its start, the bounds of its duration
/// (evaluated at its start: ?duration's; each strict where a duration constraint with < or > gave it), and its duration
/// variable (its position in TemporalParts::durations).
struct OpenAction
{
    ActionRowKey action;
    std::uint32_t start = 0;
    TemporalBound min_duration = TemporalBound { 0, false };
    TemporalBound max_duration = TemporalNetwork::unbounded;
    std::uint32_t duration = 0;

    friend bool operator==(const OpenAction&, const OpenAction&) = default;

    static constexpr std::string_view name = "OpenAction";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"action", &OpenAction::action>,
                           urd::field<"start", &OpenAction::start>,
                           urd::field<"min_duration", &OpenAction::min_duration>,
                           urd::field<"max_duration", &OpenAction::max_duration>,
                           urd::field<"duration", &OpenAction::duration>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// The end a duration variable has while its action runs.
inline constexpr std::uint32_t open_end = std::numeric_limits<std::uint32_t>::max();

/// The duration of a durative action a state still reads: the timepoints of its start and of its end (open_end while the
/// action runs; then it is a solver variable within its open action's bounds), so that it is t_end - t_start once the
/// action ended. A state keeps it while its action runs or a symbolic value or constraint reads it.
struct DurationVariable
{
    std::uint32_t start = 0;
    std::uint32_t end = open_end;

    friend bool operator==(const DurationVariable&, const DurationVariable&) = default;
    friend auto operator<=>(const DurationVariable&, const DurationVariable&) = default;

    static constexpr std::string_view name = "DurationVariable";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"start", &DurationVariable::start>, urd::field<"end", &DurationVariable::end>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A node not copied yet (copy_expression).
inline constexpr std::uint32_t unassigned_node = std::numeric_limits<std::uint32_t>::max();

/// A number in an expression over durations.
struct SymbolicNumber
{
    ygg::float_t value = 0;

    friend bool operator==(const SymbolicNumber&, const SymbolicNumber&) = default;

    static constexpr std::string_view name = "SymbolicNumber";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"value", &SymbolicNumber::value>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// The duration variable at `position` of a state's durations (TemporalParts::durations).
struct SymbolicDuration
{
    std::uint32_t position = 0;

    friend bool operator==(const SymbolicDuration&, const SymbolicDuration&) = default;

    static constexpr std::string_view name = "SymbolicDuration";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"position", &SymbolicDuration::position>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// An arithmetic operation on the nodes at `left` and `right` (earlier in the pool).
struct SymbolicOperation
{
    formalism::ArithmeticOperatorKind operation = formalism::ArithmeticOperatorKind::Add;
    std::uint32_t left = 0;
    std::uint32_t right = 0;

    friend bool operator==(const SymbolicOperation&, const SymbolicOperation&) = default;

    static constexpr std::string_view name = "SymbolicOperation";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"operation", &SymbolicOperation::operation>,
                           urd::field<"left", &SymbolicOperation::left>,
                           urd::field<"right", &SymbolicOperation::right>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A node of an expression over duration variables (any arithmetic PDDL allows: + - * /, nonlinear included), in a pool
/// whose nodes come after their operands (a state's: TemporalParts::nodes).
using SymbolicNode = std::variant<SymbolicNumber, SymbolicDuration, SymbolicOperation>;

/// A pool of expression nodes.
using SymbolicNodes = urd::Store<urd::sequence<SymbolicNode>>;

/// What an algebra over expressions of durations computes (fold): its value of a number, of a duration variable, and of
/// an operation from its operands' values.
template<typename A>
concept SymbolicAlgebra = requires(const A& algebra, ygg::float_t value, std::uint32_t position, formalism::ArithmeticOperatorKind operation) {
    typename A::Value;
    { algebra.number(value) } -> std::same_as<typename A::Value>;
    { algebra.duration(position) } -> std::same_as<typename A::Value>;
    { algebra.operation(operation, std::declval<const typename A::Value&>(), std::declval<const typename A::Value&>()) } -> std::same_as<typename A::Value>;
};

/// The value `algebra` gives the expression at `node` of `nodes`: its operands' values first, then its own.
template<SymbolicAlgebra Algebra>
typename Algebra::Value fold(const SymbolicNodes& nodes, std::uint32_t node, const Algebra& algebra)
{
    return std::visit(
        [&]<typename Node>(const Node& part) -> typename Algebra::Value
        {
            if constexpr (std::same_as<Node, SymbolicNumber>)
                return algebra.number(part.value);
            else if constexpr (std::same_as<Node, SymbolicDuration>)
                return algebra.duration(part.position);
            else
                return algebra.operation(part.operation, fold(nodes, part.left, algebra), fold(nodes, part.right, algebra));
        },
        nodes[node]);
}

/// Copies the expression at `node` of `from` into `to`, its operands first, and gives its node there: each duration
/// variable renamed by `duration(position)`, each node of `from` copied once (`copied`: from's size, `unassigned` where
/// not yet), an equal node already in `to` from `first` on reused.
template<typename Duration>
std::uint32_t copy_expression(const SymbolicNodes& from,
                              std::uint32_t node,
                              SymbolicNodes& to,
                              std::size_t first,
                              std::span<std::uint32_t> copied,
                              const Duration& duration)
{
    if (copied[node] != unassigned_node)
        return copied[node];
    auto copy = std::visit(
        [&]<typename Node>(const Node& part) -> SymbolicNode
        {
            if constexpr (std::same_as<Node, SymbolicNumber>)
                return part;
            else if constexpr (std::same_as<Node, SymbolicDuration>)
                return SymbolicDuration { duration(part.position) };
            else
                return SymbolicOperation { part.operation,
                                           copy_expression(from, part.left, to, first, copied, duration),
                                           copy_expression(from, part.right, to, first, copied, duration) };
        },
        from[node]);
    const auto kept = std::span<const SymbolicNode>(to).subspan(first);
    const auto same = std::ranges::find(kept, copy);
    if (same == kept.end())
    {
        to.push_back(copy);
        copied[node] = static_cast<std::uint32_t>(to.size() - 1);
    }
    else
        copied[node] = static_cast<std::uint32_t>(first + static_cast<std::size_t>(same - kept.begin()));
    return copied[node];
}

/// The value of a function term that depends on a duration not fixed yet: its expression, the node `node`. A fluent
/// one's numeric storage has no number for it (its value is this; StateContext::has_value reads both), an auxiliary one
/// (total-cost) is the part its accumulator does not hold. A number as soon as it does not depend on one: the numeric
/// storage's, or the accumulator's, then.
struct SymbolicValue
{
    std::uint32_t fterm = 0;
    std::uint32_t node = 0;

    friend bool operator==(const SymbolicValue&, const SymbolicValue&) = default;

    static constexpr std::string_view name = "SymbolicValue";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"fterm", &SymbolicValue::fterm>, urd::field<"node", &SymbolicValue::node>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A constraint a schedule of the state's plan meets: left comparator right, both nodes (a condition, a duration
/// constraint or an over-all condition over a value that depends on a duration not fixed yet).
struct SymbolicConstraint
{
    formalism::BooleanOperatorKind comparator = formalism::BooleanOperatorKind::Eq;
    std::uint32_t left = 0;
    std::uint32_t right = 0;

    friend bool operator==(const SymbolicConstraint&, const SymbolicConstraint&) = default;

    static constexpr std::string_view name = "SymbolicConstraint";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"comparator", &SymbolicConstraint::comparator>,
                           urd::field<"left", &SymbolicConstraint::left>,
                           urd::field<"right", &SymbolicConstraint::right>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A timed conditional effect of an open durative action whose start part held when it started (and whose over-all part
/// has held since): the action by its start timepoint, the effect by its position in the temporal part's timed effects,
/// and the objects of the effect's variables, `count` of TemporalParts::enabled_objects from `first`. Its end applies it
/// where its end part holds.
struct EnabledEffect
{
    std::uint32_t start = 0;
    std::uint32_t effect = 0;
    std::uint32_t first = 0;
    std::uint32_t count = 0;

    friend bool operator==(const EnabledEffect&, const EnabledEffect&) = default;

    static constexpr std::string_view name = "EnabledEffect";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"start", &EnabledEffect::start>,
                           urd::field<"effect", &EnabledEffect::effect>,
                           urd::field<"first", &EnabledEffect::first>,
                           urd::field<"count", &EnabledEffect::count>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A state's temporal part, unpacked (its builder's form): its open durative actions, its frontier (the timepoints a new
/// happening is ordered after), how many timed initial literals have happened, the minimal temporal network over the frontier (the
/// origin first), the durations it still reads, the values and constraints over them (a pool of expression nodes), the
/// part of total-cost that depends on them (total_cost_values: what the increments over durations not fixed yet added; its
/// node's accumulator holds the rest), and the timed effects its open actions enabled. Canonical once the stepper ordered
/// it: two states with equal facts and numeric values are the same state iff these are equal. A classical state's is
/// empty.
struct TemporalParts
{
    urd::Store<urd::sequence<OpenAction>> open;
    Frontier frontier;
    std::uint32_t til_progress = 0;
    TemporalNetwork network;
    urd::Store<urd::sequence<DurationVariable>> durations;
    urd::Store<urd::sequence<SymbolicNode>> nodes;
    urd::Store<urd::sequence<SymbolicValue>> values;
    urd::Store<urd::sequence<SymbolicConstraint>> constraints;
    urd::Store<urd::sequence<SymbolicValue>> total_cost_values;
    urd::Store<urd::sequence<EnabledEffect>> enabled;
    urd::Store<urd::sequence<std::uint32_t>> enabled_objects;

    /// Whether it has none of its parts: its network the origin alone, nothing else (a classical state's, and a temporal
    /// one's before anything happened).
    [[nodiscard]] bool empty() const noexcept { return til_progress == 0 && network.size() <= 1 && open.empty() && frontier.empty() && !extended(); }

    /// Whether it has durations, expressions over them or enabled timed effects (most temporal states have none).
    [[nodiscard]] bool extended() const noexcept
    {
        return !durations.empty() || !nodes.empty() || !values.empty() || !constraints.empty() || !total_cost_values.empty() || !enabled.empty()
               || !enabled_objects.empty();
    }

    void clear()
    {
        if (empty())
            return;
        open.clear();
        frontier.clear();
        til_progress = 0;
        network.clear();
        if (extended())
        {
            durations.clear();
            nodes.clear();
            values.clear();
            constraints.clear();
            total_cost_values.clear();
            enabled.clear();
            enabled_objects.clear();
        }
    }

    /// Whether a value or a constraint depends on a duration not fixed yet: then the solver checks the state.
    [[nodiscard]] bool symbolic() const noexcept { return !values.empty() || !constraints.empty(); }

    friend bool operator==(const TemporalParts& lhs, const TemporalParts& rhs)
    {
        return lhs.til_progress == rhs.til_progress && lhs.open == rhs.open && lhs.frontier == rhs.frontier && lhs.network.size() == rhs.network.size()
               && std::ranges::equal(lhs.network.distances(), rhs.network.distances()) && std::ranges::equal(lhs.network.strictness(), rhs.network.strictness())
               && lhs.durations == rhs.durations && lhs.nodes == rhs.nodes && lhs.values == rhs.values && lhs.constraints == rhs.constraints
               && lhs.total_cost_values == rhs.total_cost_values && lhs.enabled == rhs.enabled && lhs.enabled_objects == rhs.enabled_objects;
    }

    static constexpr std::string_view name = "TemporalParts";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &TemporalParts::open>,
                           urd::field<"frontier", &TemporalParts::frontier>,
                           urd::field<"til_progress", &TemporalParts::til_progress>,
                           urd::field<"network", &TemporalParts::network>,
                           urd::field<"durations", &TemporalParts::durations>,
                           urd::field<"nodes", &TemporalParts::nodes>,
                           urd::field<"values", &TemporalParts::values>,
                           urd::field<"constraints", &TemporalParts::constraints>,
                           urd::field<"total_cost_values", &TemporalParts::total_cost_values>,
                           urd::field<"enabled", &TemporalParts::enabled>,
                           urd::field<"enabled_objects", &TemporalParts::enabled_objects>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A state's temporal part as its record holds it: one canonical sequence of words (the counts, the open actions, the
/// frontier, the distances, the distances' strictness as bits, 64 per word, then the durations, nodes, values, constraints,
/// auxiliary values and enabled effects with their objects), field by field, so that equal parts pack to equal words; no
/// word for empty parts.
struct TemporalWords
{
    urd::flat_vector<std::uint64_t> words;

    /// Packs built parts (a builder's, written into its record: urd's AssignsBuilt).
    TemporalWords& operator=(const TemporalParts& parts);

    static constexpr std::string_view name = "TemporalWords";

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"words", &TemporalWords::words>> {}; }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }

    static constexpr auto cista_members() noexcept { return urd::Members<&TemporalWords::words> {}; }
};

/// The strictness flags of a packed temporal network, one bit each, in words of this many bits.
inline constexpr std::size_t strictness_bits_per_word = 64;

/// A temporal network packs as its size, its distances, then their strictness as bits (strictness_bits_per_word per word).
template<>
struct Packing<TemporalNetwork>
{
    template<typename Words>
    static void pack(const TemporalNetwork& network, Words& words)
    {
        words.push_back(network.size());
        for (const auto distance : network.distances())
            pack_words(distance, words);
        const auto strictness = network.strictness();
        for (std::size_t first = 0; first < strictness.size(); first += strictness_bits_per_word)
        {
            auto word = std::uint64_t { 0 };
            for (std::size_t bit = 0; bit < strictness_bits_per_word && first + bit < strictness.size(); ++bit)
                if (strictness[first + bit] != 0)
                    word |= std::uint64_t { 1 } << bit;
            words.push_back(word);
        }
    }

    static void unpack(WordReader& reader, TemporalNetwork& network)
    {
        const auto size = static_cast<std::size_t>(reader.next());
        const auto cells = size * size;
        const auto strictness = reader.words.subspan(reader.at + cells);
        network.assign(
            size,
            reader.words.subspan(reader.at, cells),
            [](std::uint64_t word) { return std::bit_cast<ygg::float_t>(word); },
            [strictness](std::size_t position) { return ((strictness[position / strictness_bits_per_word] >> (position % strictness_bits_per_word)) & 1U) != 0; });
        reader.at += cells + ((cells + strictness_bits_per_word - 1) / strictness_bits_per_word);
    }
};

/// An action binding's key packs as its two parts: the action and its row.
template<>
struct Packing<ActionRowKey>
{
    template<typename Words>
    static void pack(const ActionRowKey& key, Words& words)
    {
        words.push_back(key.get<formalism::ActionVariant<LiftedTag>>().value);
        words.push_back(key.get<ygg::Row<formalism::ActionVariant<LiftedTag>>>().value);
    }

    static void unpack(WordReader& reader, ActionRowKey& key)
    {
        const auto relation = reader.next();
        const auto row = reader.next();
        key = ActionRowKey(
            urd::detail::key_part<formalism::ActionVariant<LiftedTag>> { static_cast<urd::key_value_t<formalism::ActionVariant<LiftedTag>>>(relation) },
            urd::detail::key_part<ygg::Row<formalism::ActionVariant<LiftedTag>>> { static_cast<urd::key_value_t<ygg::Row<formalism::ActionVariant<LiftedTag>>>>(row) });
    }
};

/// Writes the packed words of `parts` into `words` (appended): its fields in order (Packing); none for empty parts.
template<typename Words>
void pack_temporal(const TemporalParts& parts, Words& words)
{
    if (!parts.empty())
        pack_words(parts, words);
}

/// Reads a record's packed words back into `parts`.
void unpack_temporal(const TemporalWords& packed, TemporalParts& parts);

inline TemporalWords& TemporalWords::operator=(const TemporalParts& parts)
{
    words.clear();
    pack_temporal(parts, words);
    return *this;
}

}

#endif
