// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_TEMPORAL_PARTS_HPP_
#define TYR_PLANNING_STATES_STORAGES_TEMPORAL_PARTS_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/states/storages/temporal_network.hpp"

#include <bit>
#include <compare>
#include <cstddef>
#include <cstdint>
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

/// A durative action started and not ended: its binding, the timepoint of its start, and the bounds of its duration
/// (evaluated at its start: ?duration's; each strict where a duration constraint with < or > gave it).
struct OpenAction
{
    ActionRowKey action;
    std::uint32_t start = 0;
    TemporalBound min_duration = TemporalBound { 0, false };
    TemporalBound max_duration = TemporalNetwork::unbounded;

    friend bool operator==(const OpenAction&, const OpenAction&) = default;

    static constexpr std::string_view name = "OpenAction";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"action", &OpenAction::action>,
                           urd::field<"start", &OpenAction::start>,
                           urd::field<"min_duration", &OpenAction::min_duration>,
                           urd::field<"max_duration", &OpenAction::max_duration>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// What a frontier timepoint is to a state variable (an FDR variable, or a fluent function term): its last writer, a reader
/// since (a condition that read it), or the over-all condition of an open action that reads it until the action ends. A
/// new happening is ordered after them as it interferes with them.
enum class TemporalRoleKind : std::uint8_t
{
    WRITER,
    READER,
    OVER_ALL,
    NUMERIC_WRITER,
    NUMERIC_READER,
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
/// timepoints, how many timed initial literals have happened, and the minimal temporal network over the frontier (the
/// origin first). Canonical once canonicalize() ordered it: two states with equal facts and numeric values are the same
/// state iff these are equal.
struct TemporalParts
{
    urd::Store<urd::sequence<OpenAction>> open;
    urd::Store<urd::sequence<TemporalRole>> roles;
    std::uint32_t til_progress = 0;
    TemporalNetwork network;

    void clear()
    {
        open.clear();
        roles.clear();
        til_progress = 0;
        network.clear();
    }

    friend bool operator==(const TemporalParts& lhs, const TemporalParts& rhs)
    {
        return lhs.til_progress == rhs.til_progress && lhs.open == rhs.open && lhs.roles == rhs.roles && lhs.network.size() == rhs.network.size()
               && std::ranges::equal(lhs.network.distances(), rhs.network.distances())
               && std::ranges::equal(lhs.network.strictness(), rhs.network.strictness());
    }

    static constexpr std::string_view name = "TemporalParts";

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"open", &TemporalParts::open>,
                           urd::field<"roles", &TemporalParts::roles>,
                           urd::field<"til_progress", &TemporalParts::til_progress>,
                           urd::field<"network", &TemporalParts::network>> {};
    }

    static constexpr auto identifying_members() noexcept { return urd::members_of(fields()); }
};

/// A state's temporal part as its record holds it: one canonical sequence of words (the counts, the open actions, the
/// roles, the distances, then the distances' strictness as bits, 64 per word), field by field, so that equal parts pack to
/// equal words.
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

/// Writes the packed words of `parts` into `words` (appended).
template<typename Words>
void pack_temporal(const TemporalParts& parts, Words& words)
{
    const auto bits = [](ygg::float_t value) { return std::bit_cast<std::uint64_t>(ygg::FloatTolerance<ygg::float_t>::canonicalize(value)); };
    words.push_back(parts.open.size());
    words.push_back(parts.roles.size());
    words.push_back(parts.til_progress);
    words.push_back(parts.network.size());
    for (const auto& open : parts.open)
    {
        words.push_back(open.action.get<formalism::Action<LiftedTag>>().value);
        words.push_back(open.action.get<ygg::Row<formalism::Action<LiftedTag>>>().value);
        words.push_back(open.start);
        words.push_back(bits(open.min_duration.value));
        words.push_back(open.min_duration.strict ? 1 : 0);
        words.push_back(bits(open.max_duration.value));
        words.push_back(open.max_duration.strict ? 1 : 0);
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
}

/// Reads packed words back into `parts`.
void unpack_temporal(std::span<const std::uint64_t> words, TemporalParts& parts);

inline TemporalWords& TemporalWords::operator=(const TemporalParts& parts)
{
    words.clear();
    pack_temporal(parts, words);
    return *this;
}

}

#endif
