// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STORAGES_WORDS_HPP_
#define TYR_PLANNING_STATES_STORAGES_WORDS_HPP_

#include <bit>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>
#include <urd/elements/concepts.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>

// How a state's unpacked parts (its temporal part, its monitors) pack into the words its record holds, and read back:
// one canonical sequence, field by field, so that equal parts pack to equal words. Generic over the parts' records: a
// number is one word (a float its canonical bits), a sequence its size and its elements, a std::variant its alternative's
// position and the alternative, a record its fields in order (urd::for_each_field). A type that packs otherwise says so
// by a specialization of Packing (the temporal network: its strictness as bits; an action binding's key: its parts).

namespace tyr::planning
{

/// Packed words being read back: the words and how far they are read.
struct WordReader
{
    std::span<const std::uint64_t> words;
    std::size_t at = 0;

    std::uint64_t next() { return words[at++]; }
};

/// A sequence a part holds: its elements read back one by one.
template<typename T>
concept PackedSequence = requires(T& sequence, const typename T::value_type& element) {
    typename T::value_type;
    sequence.clear();
    sequence.push_back(element);
    { sequence.size() } -> std::convertible_to<std::size_t>;
};

template<typename T>
inline constexpr bool is_std_variant = false;
template<typename... Ts>
inline constexpr bool is_std_variant<std::variant<Ts...>> = true;

/// A std::variant: its alternative's position, then the alternative.
template<typename T>
concept PackedVariant = is_std_variant<T>;

/// How a T packs into words (pack) and reads back (unpack).
template<typename T>
struct Packing;

template<typename T, typename Words>
void pack_words(const T& value, Words& words)
{ Packing<T>::pack(value, words); }

template<typename T>
void unpack_words(WordReader& reader, T& value)
{ Packing<T>::unpack(reader, value); }

template<typename T>
struct Packing
{
    template<typename Words>
    static void pack(const T& value, Words& words)
    {
        if constexpr (std::floating_point<T>)
            words.push_back(std::bit_cast<std::uint64_t>(ygg::FloatTolerance<ygg::float_t>::canonicalize(static_cast<ygg::float_t>(value))));
        else if constexpr (std::integral<T> || std::is_enum_v<T>)
            words.push_back(static_cast<std::uint64_t>(value));
        else if constexpr (PackedSequence<T>)
        {
            words.push_back(value.size());
            for (const auto& element : value)
                pack_words(element, words);
        }
        else if constexpr (PackedVariant<T>)
        {
            words.push_back(value.index());
            std::visit([&](const auto& alternative) { pack_words(alternative, words); }, value);
        }
        else
            urd::for_each_field<T>([&]<typename F>() { pack_words(value.*F::member, words); });
    }

    static void unpack(WordReader& reader, T& value)
    {
        if constexpr (std::floating_point<T>)
            value = static_cast<T>(std::bit_cast<ygg::float_t>(reader.next()));
        else if constexpr (std::integral<T> || std::is_enum_v<T>)
            value = static_cast<T>(reader.next());
        else if constexpr (PackedSequence<T>)
        {
            value.clear();
            const auto size = reader.next();
            for (std::uint64_t i = 0; i < size; ++i)
            {
                auto element = typename T::value_type {};
                unpack_words(reader, element);
                value.push_back(element);
            }
        }
        else if constexpr (PackedVariant<T>)
        {
            const auto position = reader.next();
            // The alternative at `position`, by one fold over the alternatives.
            [&]<std::size_t... I>(std::index_sequence<I...> /*alternatives*/)
            {
                static_cast<void>(((position == I && (value = read_alternative<std::variant_alternative_t<I, T>>(reader), true)) || ...));
            }(std::make_index_sequence<std::variant_size_v<T>> {});
        }
        else
            urd::for_each_field<T>([&]<typename F>() { unpack_words(reader, value.*F::member); });
    }

private:
    template<typename A>
    static A read_alternative(WordReader& reader)
    {
        auto alternative = A {};
        unpack_words(reader, alternative);
        return alternative;
    }
};

}

#endif
