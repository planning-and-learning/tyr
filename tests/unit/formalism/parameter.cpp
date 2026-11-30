// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/parameter_position.hpp"

#include <concepts>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/core/config.hpp>

static_assert(std::constructible_from<tyr::formalism::ParameterPosition, ygg::uint_t>);
static_assert(std::totally_ordered<tyr::formalism::ParameterPosition>);
static_assert(std::same_as<tyr::formalism::ParameterList, urd::Store<urd::sequence<tyr::formalism::ParameterPosition>>>);
