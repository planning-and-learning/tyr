// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DECLARATIONS_HPP_
#define TYR_DECLARATIONS_HPP_

#include <concepts>
#include <cstdint>

namespace tyr
{

struct GroundTag
{
    static constexpr auto name = "Ground";
};

struct LiftedTag
{
    static constexpr auto name = "Lifted";
};

template<typename Tag>
concept TaskKind = std::same_as<Tag, GroundTag> || std::same_as<Tag, LiftedTag>;

/// The environments: what a transition leads to, as tyr lists it. A successor function names its environment as its first
/// template argument (successor<DeterministicTag>(...)); an action names the environment its effects need (Action<T, E>:
/// a deterministic action has no choices of nature, a nondeterministic one oneofs, a probabilistic one probabilistic
/// effects, a general one both, nested freely).
/// Nothing: a transition has one successor state.
struct DeterministicTag
{
    static constexpr auto name = "Deterministic";
};

/// A transition has several outcomes, all listed, without probabilities (oneof).
struct NondeterministicTag
{
    static constexpr auto name = "Nondeterministic";
};

/// All of a transition's outcomes listed, each with its probability (probabilistic).
struct ProbabilisticTag
{
    static constexpr auto name = "Probabilistic";
};

/// The general case, which the others specialize: all of a transition's distributions over outcomes listed, each with all
/// its outcomes and their probabilities (oneof and probabilistic effects, in any nesting).
struct GeneralTag
{
    static constexpr auto name = "General";
};

template<typename E>
concept EnvironmentTag =
    std::same_as<E, DeterministicTag> || std::same_as<E, NondeterministicTag> || std::same_as<E, ProbabilisticTag> || std::same_as<E, GeneralTag>;

/// The environments in which nature acts: a transition has outcomes (every one but the deterministic).
template<typename E>
concept NatureEnvironment = std::same_as<E, NondeterministicTag> || std::same_as<E, ProbabilisticTag> || std::same_as<E, GeneralTag>;

/// The environments whose outcomes carry their probabilities.
template<typename E>
concept ChanceEnvironment = std::same_as<E, ProbabilisticTag> || std::same_as<E, GeneralTag>;

enum class CostMode : std::uint8_t
{
    UNIT,
    GENERAL,
    GENERAL_PLUS_ONE  ///< GENERAL's cost + 1, so that no action is free. Of heuristics only, and not admissible for the metric.
};

}

#endif
