// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_STATIC_EXTENSIONS_HPP_
#define TYR_DATALOG_LIFTED_STATIC_EXTENSIONS_HPP_

#include "tyr/datalog/lifted/kckp/workspaces/rule.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <cassert>
#include <span>
#include <urd/elements/flat.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vefr/kckp/kckp.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{

/// Scratch of for_each_static_extension.
struct StaticExtensionWorkspace
{
    urd::Store<urd::sequence<urd::data<vefr::kckp::Vertex>>> prefix;
    vefr::kckp::Workspace kckp;
    urd::flat_vector<urd::index<formalism::Object>> extension;
};

/// Calls `callback` with the objects of the rule's remaining variables for each binding that extends the objects of its first
/// variables and is consistent with the rule's static consistency graph: the pairwise static constraints of its body.
template<typename Callback>
void for_each_static_extension(const ConstRuleWorkspace<LiftedTag>& rule,
                               std::span<const urd::index<formalism::Object>> prefix,
                               StaticExtensionWorkspace& workspace,
                               Callback callback)
{
    const auto& graph = rule.static_consistency_graph().graph();
    assert(prefix.size() <= graph.num_parts());

    workspace.prefix.clear();
    for (ygg::uint_t partition = 0; partition < prefix.size(); ++partition)
    {
        const auto vertex = graph.find_vertex(partition, static_cast<ygg::uint_t>(prefix[partition].value));
        if (!vertex)
            return;
        workspace.prefix.push_back(*vertex);
    }

    vefr::kckp::KCKP(graph).for_each_compatible_extension(
        workspace.prefix,
        workspace.kckp,
        [&](std::span<const urd::data<vefr::kckp::Vertex>> extension)
        {
            workspace.extension.clear();
            for (const auto vertex : extension)
                workspace.extension.push_back(urd::index<formalism::Object>(graph.label(vertex)));
            callback(std::span<const urd::index<formalism::Object>>(workspace.extension.data(), workspace.extension.size()));
        });
}

}

#endif
