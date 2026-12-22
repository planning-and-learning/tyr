// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/ground/match_tree/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/node_view.hpp"
#include "tyr/planning/successors/ground/match_tree/nodes/variable_data.hpp"
#include "tyr/planning/successors/ground/match_tree/repository.hpp"

#include <concepts>

template<typename Tag>
concept VariableSelectorContract =
    std::constructible_from<urd::index<tyr::planning::match_tree::VariableSelectorNode<Tag>>, ygg::uint_t>
    && std::totally_ordered<urd::index<tyr::planning::match_tree::VariableSelectorNode<Tag>>>
    && std::totally_ordered<urd::data<tyr::planning::match_tree::VariableSelectorNode<Tag>>>
    && std::totally_ordered<urd::index_view<tyr::planning::match_tree::VariableSelectorNode<Tag>, tyr::planning::match_tree::Repository<Tag>>>
    && requires(urd::data<tyr::planning::match_tree::VariableSelectorNode<Tag>>& data,
                const urd::index_view<tyr::planning::match_tree::VariableSelectorNode<Tag>, tyr::planning::match_tree::Repository<Tag>>& view) {
           data.index;
           data.variable;
           data.values;
           data.value_children;
           data.dontcare_child;
           view.variable();
           view.values();
           view.value_children();
           view.dontcare_child();
       };

using MatchTreeTags = boost::mp11::mp_list<tyr::formalism::ActionVariant<::tyr::GroundTag>, tyr::formalism::Axiom<::tyr::GroundTag>>;
static_assert([]<typename... Tags>(boost::mp11::mp_list<Tags...>) { return (VariableSelectorContract<Tags> && ...); }(MatchTreeTags {}));
