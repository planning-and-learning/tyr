// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_STATIC_EXTENSIONS_HPP_
#define TYR_DATALOG_LIFTED_STATIC_EXTENSIONS_HPP_

#include "tyr/datalog/lifted/kckp/workspaces/rule.hpp"
#include "tyr/datalog/lifted/workspaces/program.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"

#include <cassert>
#include <span>
#include <stdexcept>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <vefr/kckp/kckp.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::datalog
{

/// Calls `callback` with the objects of the remaining variables of `rule` (a rule of the program `program` works on) for
/// each binding that extends the objects of its first variables and is consistent with the rule's static consistency
/// graph: the pairwise static constraints of its body. std::logic_error for a rule the program does not evaluate.
template<AnnotationPolicyConcept AP, TerminationPolicyConcept TP, RuleCostPolicyConcept CP, typename Callback>
void for_each_static_extension(ProgramWorkspace<LiftedTag, AP, TP, CP>& program,
                               formalism::RuleView<LiftedTag> rule,
                               std::span<const urd::index<formalism::Object>> prefix,
                               Callback callback)
{
    const auto& const_rule = program.const_workspace->engine.rules[rule.index().value];
    const auto& rule_workspace = program.engine.rules[rule.index().value];
    if (!const_rule || !rule_workspace)
        throw std::logic_error("for_each_static_extension: the program does not evaluate the rule.");
    auto& workspace = rule_workspace->common.static_extension;
    const auto& graph = const_rule->static_consistency_graph().graph();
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
