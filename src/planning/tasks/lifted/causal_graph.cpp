// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "causal_graph.hpp"

#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/predicate_view.hpp"

#include <algorithm>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

bool counts(formalism::ConjunctiveEffectView<GroundTag> effect) { return !effect.numeric_effects().empty() || effect.total_cost_effect().has_value(); }

TaskCausalGraph create_causal_graph(formalism::TaskView<GroundTag> task)
{
    using Edge = std::pair<CausalVertexIndex, CausalVertexIndex>;
    auto indices = urd::Map<CausalVertexLabel, CausalVertexIndex> {};
    auto labels = urd::Sequence<CausalVertexLabel> {};
    auto edges = urd::Sequence<Edge> {};
    auto sources = urd::Sequence<CausalVertexIndex> {};

    const auto get_or_create_vertex = [&](CausalVertexLabel label)
    {
        const auto [it, inserted] = indices.try_emplace(label, static_cast<ygg::uint_t>(labels.size()));
        if (inserted)
            labels.push_back(label);
        return it->second;
    };
    const auto add_source = [&](CausalVertexLabel label) { sources.push_back(get_or_create_vertex(label)); };
    const auto add_edge = [&](CausalVertexLabel source, CausalVertexLabel target)
    { edges.emplace_back(get_or_create_vertex(source), get_or_create_vertex(target)); };
    const auto from = [&](CausalVertexLabel source) { return [&add_edge, source](CausalVertexLabel target) { add_edge(source, target); }; };
    const auto to = [&](CausalVertexLabel target) { return [&add_edge, target](CausalVertexLabel source) { add_edge(source, target); }; };

    for_each_vertex_label(task.goal(), add_source);
    for (const auto element : task.ground_actions())
    {
        const auto action = std::get<formalism::ActionView<GroundTag, DeterministicTag>>(element.variant());
        for_each_vertex_label(action.condition(), from(action.index()));

        if (std::ranges::any_of(action.effects(), [](const auto effect) { return !effect.effect().numeric_effects().empty(); }))
            add_source(action.index());

        const auto num_counting = std::ranges::count_if(action.effects(), [](const auto effect) { return counts(effect.effect()); });
        for (const auto effect : action.effects())
        {
            for_each_vertex_label(effect.effect(), to(action.index()));
            for_each_vertex_label(effect.effect(), to(effect.index()));
            for_each_vertex_label(effect.condition(), from(effect.index()));
            if (!counts(effect.effect()))
                continue;
            add_edge(action.index(), effect.index());
            // Two that differ only in facts would become one without them, and count once: the action needs these facts.
            if (num_counting > 1)
                for_each_vertex_label(effect.effect(), from(action.index()));
        }
    }
    for (const auto axiom : task.ground_axioms())
        for_each_vertex_label(axiom.body(), from(axiom.head().index()));
    return { CausalGraph(urd::graph_data<Edge, CausalVertexLabel> { labels.size(), edges, {}, labels }), sources };
}

}
