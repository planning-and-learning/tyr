// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/literal_data.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <concepts>
#include <urd/elements/data.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::tests::formalism_literal
{

/// A literal is a value (as an FDR fact): no index; its view holds its record.
template<typename Entity>
concept LiteralContract = std::totally_ordered<urd::data<Entity>>
                          && requires(urd::data<Entity>& data, const urd::owning_view<Entity, tyr::formalism::Repository>& view) {
                                 data.atom;
                                 data.polarity;
                                 view.atom();
                                 view.polarity();
                             };

static_assert(LiteralContract<tyr::formalism::Literal<::tyr::LiftedTag, tyr::formalism::StaticTag>>);
static_assert(std::same_as<urd::owning_view<tyr::formalism::Literal<::tyr::LiftedTag, tyr::formalism::StaticTag>, tyr::formalism::Repository>,
                           tyr::formalism::LiteralView<::tyr::LiftedTag, tyr::formalism::StaticTag>>);
static_assert(LiteralContract<tyr::formalism::Literal<::tyr::LiftedTag, tyr::formalism::FluentTag>>);
static_assert(std::same_as<urd::owning_view<tyr::formalism::Literal<::tyr::LiftedTag, tyr::formalism::FluentTag>, tyr::formalism::Repository>,
                           tyr::formalism::LiteralView<::tyr::LiftedTag, tyr::formalism::FluentTag>>);
static_assert(LiteralContract<tyr::formalism::Literal<::tyr::LiftedTag, tyr::formalism::DerivedTag>>);
static_assert(std::same_as<urd::owning_view<tyr::formalism::Literal<::tyr::LiftedTag, tyr::formalism::DerivedTag>, tyr::formalism::Repository>,
                           tyr::formalism::LiteralView<::tyr::LiftedTag, tyr::formalism::DerivedTag>>);
static_assert(LiteralContract<tyr::formalism::Literal<::tyr::GroundTag, tyr::formalism::StaticTag>>);
static_assert(std::same_as<urd::owning_view<tyr::formalism::Literal<::tyr::GroundTag, tyr::formalism::StaticTag>, tyr::formalism::Repository>,
                           tyr::formalism::LiteralView<::tyr::GroundTag, tyr::formalism::StaticTag>>);
static_assert(LiteralContract<tyr::formalism::Literal<::tyr::GroundTag, tyr::formalism::FluentTag>>);
static_assert(std::same_as<urd::owning_view<tyr::formalism::Literal<::tyr::GroundTag, tyr::formalism::FluentTag>, tyr::formalism::Repository>,
                           tyr::formalism::LiteralView<::tyr::GroundTag, tyr::formalism::FluentTag>>);
static_assert(LiteralContract<tyr::formalism::Literal<::tyr::GroundTag, tyr::formalism::DerivedTag>>);
static_assert(std::same_as<urd::owning_view<tyr::formalism::Literal<::tyr::GroundTag, tyr::formalism::DerivedTag>, tyr::formalism::Repository>,
                           tyr::formalism::LiteralView<::tyr::GroundTag, tyr::formalism::DerivedTag>>);

}  // namespace tyr::tests::formalism_literal
