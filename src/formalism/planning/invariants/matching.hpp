// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_INVARIANTS_MATCHING_HPP_
#define TYR_FORMALISM_PLANNING_INVARIANTS_MATCHING_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_data.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/unification/substitution.hpp"

#include <cstddef>
#include <optional>
#include <urd/elements/builder.hpp>
#include <urd/elements/data.hpp>

namespace tyr::formalism::invariant
{

using InvariantSubstitution = unification::SubstitutionFunction<Term>;

/// Whether `pattern`, an atom of an invariant with these numbers of rigid and counted variables, covers `element`: some
/// instance of its counted variables makes it `element`, its rigid variables as they are.
bool covers(std::size_t num_rigid_variables,
            std::size_t num_counted_variables,
            const urd::data<Atom<LiftedTag, FluentTag>>& pattern,
            const urd::data<Atom<LiftedTag, FluentTag>>& element);

/// Whether some atom of the candidate covers `element`.
bool covers(const urd::builder<Invariant, Repository>& inv, const urd::data<Atom<LiftedTag, FluentTag>>& element);

/// The substitution of every variable of the invariant that makes `pattern` the ground atom, if any.
std::optional<InvariantSubstitution> match_invariant_against_ground_atom(std::size_t num_rigid_variables,
                                                                         std::size_t num_counted_variables,
                                                                         const urd::data<Atom<LiftedTag, FluentTag>>& pattern,
                                                                         const urd::data<Atom<LiftedTag, FluentTag>>& ground_atom);

}  // namespace tyr::formalism::invariant

#endif
