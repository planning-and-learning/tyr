// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/negative_fact_data.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/node_view.hpp"
#include "tyr/planning/successors/ground/match_tree/repository.hpp"

#include <boost/mp11/detail/mp_list.hpp>
#include <concepts>
#include <urd/elements/data.hpp>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <yggdrasil/core/config.hpp>

template<typename Tag>
concept NegativeFactSelectorContract =
    std::constructible_from<urd::index<tyr::planning::match_tree::NegativeFactSelectorNode<Tag>>, ygg::uint_t>
    && std::totally_ordered<urd::index<tyr::planning::match_tree::NegativeFactSelectorNode<Tag>>>
    && std::totally_ordered<urd::data<tyr::planning::match_tree::NegativeFactSelectorNode<Tag>>>
    && std::totally_ordered<urd::index_view<tyr::planning::match_tree::NegativeFactSelectorNode<Tag>, tyr::planning::match_tree::Repository<Tag>>>
    && requires(urd::data<tyr::planning::match_tree::NegativeFactSelectorNode<Tag>>& data,
                const urd::index_view<tyr::planning::match_tree::NegativeFactSelectorNode<Tag>, tyr::planning::match_tree::Repository<Tag>>& view) {
           data.index;
           data.variable;
           data.value;
           data.true_child;
           data.dontcare_child;
           view.variable();
           view.value();
           view.true_child();
           view.dontcare_child();
       };

using MatchTreeTags = boost::mp11::mp_list<tyr::formalism::ActionVariant<::tyr::GroundTag>, tyr::formalism::Axiom<::tyr::GroundTag>>;
static_assert([]<typename... Tags>(boost::mp11::mp_list<Tags...>) { return (NegativeFactSelectorContract<Tags> && ...); }(MatchTreeTags {}));
