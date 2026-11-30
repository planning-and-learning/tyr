// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_TEMPORAL_PARTS_HPP_
#define TYR_PLANNING_STATES_STORAGES_TEMPORAL_PARTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/enums.hpp"
#include "tyr/planning/states/storages/temporal_network.hpp"

#include <bit>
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
using ActionRowKey = urd::key<formalism::Action<LiftedTag>, ygg::Row<formalism::Action<LiftedTag>>>;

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

/// What a node of a symbolic expression is: a number, a duration variable, or an arithmetic operation on two nodes.
enum class SymbolicKind : std::uint8_t
{
    CONSTANT,
    DURATION,
    ADD,
    SUB,
    MUL,
    DIV,
};

/// A kind's name (its serialization, as the formalism's enums: to_string).
constexpr std::string_view to_string(SymbolicKind kind)
{
    switch (kind)
    {
        case SymbolicKind::CONSTANT:
            return "constant";
        case SymbolicKind::DURATION:
            return "duration";
        case SymbolicKind::ADD:
            return "add";
        case SymbolicKind::SUB:
            return "sub";
        case SymbolicKind::MUL:
            return "mul";
        case SymbolicKind::DIV:
            return "div";
    }
    return "";
}

/// A node of an expression over duration variables (any arithmetic PDDL allows: + - * /, nonlinear included), in a
/// state's pool (TemporalParts::nodes): a CONSTANT its `value`, a DURATION the variable at `left` (its position in
/// TemporalParts::durations), an operation its operands, the nodes at `left` and `right` (earlier in the pool).
struct SymbolicNode
{
    SymbolicKind kind = SymbolicKind::CONSTANT;
    std::uint32_t left = 0;
    std::uint32_t right = 0;
    ygg::float_t value = 0;

    friend bool operator==(const SymbolicNode&, const SymbolicNode&) = default;

    static constexpr std::string_view name = "SymbolicNode";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"kind", &SymbolicNode::kind>,
                           urd::field<"left", &SymbolicNode::left>,
                           urd::field<"right", &SymbolicNode::right>,
                           urd::field<"value", &SymbolicNode::value>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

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

/// What a frontier timepoint is to a state variable (an FDR variable, or a fluent function term): its last writer, a reader
/// since (a condition that read it), or the over-all condition of an open action that reads it until the action ends. A
/// new happening is ordered after them as it interferes with them. In a task with formulas over the state trajectory
/// (PDDL 3), the latest happening (each new one is at it or after it: the states follow in time) and the anchors of the
/// monitors' windows (`variable` the anchor's number) are frontier timepoints too.
enum class TemporalRoleKind : std::uint8_t
{
    WRITER,
    READER,
    OVER_ALL,
    NUMERIC_WRITER,
    NUMERIC_READER,
    LATEST,
    ANCHOR,
};

/// A role's name (its serialization, as the formalism's enums: to_string).
constexpr std::string_view to_string(TemporalRoleKind kind)
{
    switch (kind)
    {
        case TemporalRoleKind::WRITER:
            return "writer";
        case TemporalRoleKind::READER:
            return "reader";
        case TemporalRoleKind::OVER_ALL:
            return "over_all";
        case TemporalRoleKind::NUMERIC_WRITER:
            return "numeric_writer";
        case TemporalRoleKind::NUMERIC_READER:
            return "numeric_reader";
        case TemporalRoleKind::LATEST:
            return "latest";
        case TemporalRoleKind::ANCHOR:
            return "anchor";
    }
    return "";
}

struct TemporalRole
{
    TemporalRoleKind kind = TemporalRoleKind::WRITER;
    std::uint32_t variable = 0;
    std::uint32_t timepoint = 0;

    friend bool operator==(const TemporalRole&, const TemporalRole&) = default;
    friend auto operator<=>(const TemporalRole&, const TemporalRole&) = default;

    static constexpr std::string_view name = "TemporalRole";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"kind", &TemporalRole::kind>,
                           urd::field<"variable", &TemporalRole::variable>,
                           urd::field<"timepoint", &TemporalRole::timepoint>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A state's temporal part, unpacked (its builder's form): its open durative actions, the roles of its frontier
/// timepoints, how many timed initial literals have happened, the minimal temporal network over the frontier (the
/// origin first), the durations it still reads, the values and constraints over them (a pool of expression nodes), the
/// part of total-cost that depends on them (auxiliary_values: what the increments over durations not fixed yet added; its
/// node's accumulator holds the rest), and the timed effects its open actions enabled. Canonical once the stepper ordered
/// it: two states with equal facts and numeric values are the same state iff these are equal. A classical state's is
/// empty.
struct TemporalParts
{
    urd::Store<urd::sequence<OpenAction>> open;
    urd::Store<urd::sequence<TemporalRole>> roles;
    std::uint32_t til_progress = 0;
    TemporalNetwork network;
    urd::Store<urd::sequence<DurationVariable>> durations;
    urd::Store<urd::sequence<SymbolicNode>> nodes;
    urd::Store<urd::sequence<SymbolicValue>> values;
    urd::Store<urd::sequence<SymbolicConstraint>> constraints;
    urd::Store<urd::sequence<SymbolicValue>> auxiliary_values;
    urd::Store<urd::sequence<EnabledEffect>> enabled;
    urd::Store<urd::sequence<std::uint32_t>> enabled_objects;

    /// Whether it has none of its parts: its network the origin alone, nothing else (a classical state's, and a temporal
    /// one's before anything happened).
    [[nodiscard]] bool empty() const noexcept { return til_progress == 0 && network.size() <= 1 && open.empty() && roles.empty() && !extended(); }

    /// Whether it has durations, expressions over them or enabled timed effects (most temporal states have none).
    [[nodiscard]] bool extended() const noexcept
    {
        return !durations.empty() || !nodes.empty() || !values.empty() || !constraints.empty() || !auxiliary_values.empty() || !enabled.empty()
               || !enabled_objects.empty();
    }

    void clear()
    {
        if (empty())
            return;
        open.clear();
        roles.clear();
        til_progress = 0;
        network.clear();
        if (extended())
        {
            durations.clear();
            nodes.clear();
            values.clear();
            constraints.clear();
            auxiliary_values.clear();
            enabled.clear();
            enabled_objects.clear();
        }
    }

    /// Whether a value or a constraint depends on a duration not fixed yet: then the solver checks the state.
    [[nodiscard]] bool symbolic() const noexcept { return !values.empty() || !constraints.empty(); }

    friend bool operator==(const TemporalParts& lhs, const TemporalParts& rhs)
    {
        return lhs.til_progress == rhs.til_progress && lhs.open == rhs.open && lhs.roles == rhs.roles && lhs.network.size() == rhs.network.size()
               && std::ranges::equal(lhs.network.distances(), rhs.network.distances()) && std::ranges::equal(lhs.network.strictness(), rhs.network.strictness())
               && lhs.durations == rhs.durations && lhs.nodes == rhs.nodes && lhs.values == rhs.values && lhs.constraints == rhs.constraints
               && lhs.auxiliary_values == rhs.auxiliary_values && lhs.enabled == rhs.enabled && lhs.enabled_objects == rhs.enabled_objects;
    }

    static constexpr std::string_view name = "TemporalParts";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &TemporalParts::open>,
                           urd::field<"roles", &TemporalParts::roles>,
                           urd::field<"til_progress", &TemporalParts::til_progress>,
                           urd::field<"network", &TemporalParts::network>,
                           urd::field<"durations", &TemporalParts::durations>,
                           urd::field<"nodes", &TemporalParts::nodes>,
                           urd::field<"values", &TemporalParts::values>,
                           urd::field<"constraints", &TemporalParts::constraints>,
                           urd::field<"auxiliary_values", &TemporalParts::auxiliary_values>,
                           urd::field<"enabled", &TemporalParts::enabled>,
                           urd::field<"enabled_objects", &TemporalParts::enabled_objects>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A state's temporal part as its record holds it: one canonical sequence of words (the counts, the open actions, the
/// roles, the distances, the distances' strictness as bits, 64 per word, then the durations, nodes, values, constraints,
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

/// Writes the packed words of `parts` into `words` (appended): none for empty parts.
template<typename Words>
void pack_temporal(const TemporalParts& parts, Words& words)
{
    if (parts.empty())
        return;
    const auto bits = [](ygg::float_t value) { return std::bit_cast<std::uint64_t>(ygg::FloatTolerance<ygg::float_t>::canonicalize(value)); };
    words.push_back(parts.open.size());
    words.push_back(parts.roles.size());
    words.push_back(parts.til_progress);
    words.push_back(parts.network.size());
    // The durations, expressions and enabled effects only where the part has any (most states have none): a word
    // saying whether, then their counts.
    const auto extended = parts.extended();
    words.push_back(extended ? 1 : 0);
    if (extended)
    {
        words.push_back(parts.durations.size());
        words.push_back(parts.nodes.size());
        words.push_back(parts.values.size());
        words.push_back(parts.constraints.size());
        words.push_back(parts.auxiliary_values.size());
        words.push_back(parts.enabled.size());
        words.push_back(parts.enabled_objects.size());
    }
    for (const auto& open : parts.open)
    {
        words.push_back(open.action.get<formalism::Action<LiftedTag>>().value);
        words.push_back(open.action.get<ygg::Row<formalism::Action<LiftedTag>>>().value);
        words.push_back(open.start);
        words.push_back(bits(open.min_duration.value));
        words.push_back(open.min_duration.strict ? 1 : 0);
        words.push_back(bits(open.max_duration.value));
        words.push_back(open.max_duration.strict ? 1 : 0);
        words.push_back(open.duration);
    }
    for (const auto& role : parts.roles)
    {
        words.push_back(static_cast<std::uint64_t>(role.kind));
        words.push_back(role.variable);
        words.push_back(role.timepoint);
    }
    for (const auto distance : parts.network.distances())
        words.push_back(bits(distance));
    const auto strictness = parts.network.strictness();
    for (std::size_t first = 0; first < strictness.size(); first += strictness_bits_per_word)
    {
        auto word = std::uint64_t { 0 };
        for (std::size_t bit = 0; bit < strictness_bits_per_word && first + bit < strictness.size(); ++bit)
            if (strictness[first + bit] != 0)
                word |= std::uint64_t { 1 } << bit;
        words.push_back(word);
    }
    for (const auto& duration : parts.durations)
    {
        words.push_back(duration.start);
        words.push_back(duration.end);
    }
    for (const auto& node : parts.nodes)
    {
        words.push_back(static_cast<std::uint64_t>(node.kind));
        words.push_back(node.left);
        words.push_back(node.right);
        words.push_back(bits(node.value));
    }
    for (const auto& value : parts.values)
    {
        words.push_back(value.fterm);
        words.push_back(value.node);
    }
    for (const auto& constraint : parts.constraints)
    {
        words.push_back(static_cast<std::uint64_t>(constraint.comparator));
        words.push_back(constraint.left);
        words.push_back(constraint.right);
    }
    for (const auto& value : parts.auxiliary_values)
    {
        words.push_back(value.fterm);
        words.push_back(value.node);
    }
    for (const auto& enabled : parts.enabled)
    {
        words.push_back(enabled.start);
        words.push_back(enabled.effect);
        words.push_back(enabled.first);
        words.push_back(enabled.count);
    }
    for (const auto object : parts.enabled_objects)
        words.push_back(object);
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
