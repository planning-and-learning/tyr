// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_fact_data.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <concepts>
#include <optional>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>

namespace tyr::tests::planning_fdr_fact
{

template<typename Entity>
concept FdrFactContract = std::totally_ordered<urd::data<Entity>> && std::totally_ordered<urd::borrowed_view<Entity, tyr::formalism::Repository>>
                          && requires(urd::data<Entity>& data, const urd::borrowed_view<Entity, tyr::formalism::Repository>& view) {
                                 data.variable;
                                 data.value;
                                 { data == data } -> std::same_as<bool>;
                                 view.variable();
                                 view.value();
                                 view.has_value();
                                 {
                                     view.atom_index()
                                 } -> std::same_as<std::optional<urd::index<tyr::formalism::Atom<tyr::GroundTag, tyr::formalism::FluentTag>>>>;
                                 { view.atom() } -> std::same_as<std::optional<tyr::formalism::AtomView<tyr::GroundTag, tyr::formalism::FluentTag>>>;
                                 { view == view } -> std::same_as<bool>;
                                 { view < view } -> std::same_as<bool>;
                             };

static_assert(FdrFactContract<tyr::formalism::FDRFact<tyr::formalism::FluentTag>>);
static_assert(std::same_as<urd::borrowed_view<tyr::formalism::FDRFact<tyr::formalism::FluentTag>, tyr::formalism::Repository>,
                           tyr::formalism::FDRFactView<tyr::formalism::FluentTag>>);
// A fact computed on the fly is held by its view; it reads and compares as a stored one.
static_assert(std::totally_ordered<urd::owning_view<tyr::formalism::FDRFact<tyr::formalism::FluentTag>, tyr::formalism::Repository>>);

}  // namespace tyr::tests::planning_fdr_fact
