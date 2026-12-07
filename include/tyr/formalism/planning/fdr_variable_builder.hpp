// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_FDR_VARIABLE_BUILDER_HPP_
#define TYR_FORMALISM_PLANNING_FDR_VARIABLE_BUILDER_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_builder.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/fdr_variable_data.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"

#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// The builder of FDRVariable: its record's members, each the counterpart of its record's.
template<::tyr::formalism::FactKind T, typename C>
struct builder<::tyr::formalism::FDRVariable<T>, C>
{
    urd::key<::tyr::formalism::FDRVariable<T>> index;
    urd::Store<urd::sequence<urd::child<::tyr::formalism::Atom<::tyr::GroundTag, T>, C>>> atoms;

    static constexpr auto fields() noexcept { return urd::Fields<urd::field<"atoms", &builder::atoms>> {}; }
};

}  // namespace urd

#endif
