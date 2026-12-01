// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_DETAIL_BUILT_INSERT_INSTANTIATIONS_HPP_
#define TYR_FORMALISM_DETAIL_BUILT_INSERT_INSTANTIATIONS_HPP_

// Interning a builder of the formalism (Repository::insert(builder, Builder&)) instantiates the interning of every type
// below it, so the library instantiates it once per builder type (src/formalism/repository_symbols_*.cpp); the sources
// that intern builders include this opt-in list of those instantiations (brokkr's template rule T3; about 0.25 GB per
// includer, so not every user of the repository includes it).

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/repository.hpp"

#include <yggdrasil/formalism/built_insert_instantiations.hpp>

/// Explicit instantiations (PREFIX extern: declarations) of interning a view of a lifted action binding being built (an
/// ActionRowBuilderView: what a transition's label holds), as interning its builder.
// NOLINTBEGIN(cppcoreguidelines-macro-usage): the macro expands to explicit instantiations, which no function gives
#define TYR_FORMALISM_BINDING_VIEW_INSERT(PREFIX)                                                                                        \
    PREFIX template std::pair<urd::index_view<ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>,                                    \
                                              tyr::formalism::Repository::Owner<ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>>, \
                                              ygg::formalism::key_t<ygg::Row<tyr::formalism::ActionVariant<tyr::LiftedTag>>>>,             \
                              bool>                                                                                                       \
    ygg::formalism::KeyedRepository<tyr::formalism::Repository>::insert<tyr::formalism::ActionRowBuilderView, tyr::formalism::Builder>(  \
        const tyr::formalism::ActionRowBuilderView&,                                                                                      \
        tyr::formalism::Builder&);
// NOLINTEND(cppcoreguidelines-macro-usage)

#ifndef TYR_HEADER_INSTANTIATION
YGG_FORMALISM_BUILT_INSERTS(extern, tyr::formalism::Builder, 0, 136)
TYR_FORMALISM_BINDING_VIEW_INSERT(extern)
#endif

#endif
