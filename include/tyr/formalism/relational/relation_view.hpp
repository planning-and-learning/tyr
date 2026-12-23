// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_RELATIONAL_RELATION_VIEW_HPP_
#define TYR_FORMALISM_RELATIONAL_RELATION_VIEW_HPP_

#include "tyr/formalism/relational/declarations.hpp"
#include "yggdrasil/formalism/relation_view.hpp"
#include "yggdrasil/formalism/relation_view_concepts.hpp"
#include "yggdrasil/formalism/repository.hpp"
#include "yggdrasil/formalism/scratch_relation.hpp"

#include <algorithm>
#include <cassert>
#include <concepts>
#include <iterator>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <urd/elements/view.hpp>
#include <utility>

namespace tyr::formalism::relational
{
/// Whether a relation's view reads the scratch relation `out`: its context is out's repository (a builder's view of out;
/// an interned view of a relation of another repository reads none). An operation's output is none of its inputs.
template<ygg::RelationViewConcept<ygg::Schema> V>
[[nodiscard]] bool reads(const V& view, const ygg::FreeScratchRelation& out) noexcept
{ return &view.context() == &out.rows; }

}  // namespace tyr::formalism::relational

#endif
