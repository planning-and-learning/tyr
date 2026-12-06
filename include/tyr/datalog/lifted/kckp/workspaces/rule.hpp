// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_DATALOG_LIFTED_WORKSPACES_RULE_HPP_
#define TYR_DATALOG_LIFTED_WORKSPACES_RULE_HPP_

#include "tyr/datalog/declarations.hpp"
#include "tyr/datalog/lifted/kckp/consistency_graph.hpp"
#include "tyr/datalog/rule_evaluation.hpp"
#include "tyr/datalog/statistics/rule.hpp"
#include "tyr/declarations.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/datalog/rule_body_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/object_view.hpp"

#include <cassert>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/index.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <vefr/kckp/delta_kckp.hpp>
#include <vefr/kckp/kckp.hpp>

namespace tyr::datalog
{

struct ApplicabilityCache
{
    bool static_nullary = false;
    bool dynamic_nullary = false;

    void clear() noexcept
    {
        static_nullary = false;
        dynamic_nullary = false;
    }
};

/// The scratch of a rule's static extensions (for_each_static_extension), kept prepared for its static consistency graph.
struct StaticExtensionWorkspace
{
    urd::Store<urd::sequence<urd::data<vefr::kckp::Vertex>>> prefix;
    vefr::kckp::Workspace kckp;
    urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat> extension;
};

/// The heads of kind F of a rule's binding.
template<typename F>
using HeadBindings = urd::Store<urd::sequence<formalism::PredicateRowKey<F>>>;

template<>
struct RuleWorkspace<LiftedTag>
{
    struct Common
    {
        explicit Common(const StaticConsistencyGraph& static_consistency_graph_);

        void initialize_iteration(const AssignmentSets& assignment_sets);

        void clear() noexcept;

        /// KCKP
        const StaticConsistencyGraph* static_consistency_graph;
        vefr::kckp::DeltaKCKP kckp;
        StaticExtensionWorkspace static_extension;

        /// Statistics
        RuleStatistics statistics;
    };

    /// @brief Each iteration consists of
    /// - generate all k-cliques
    /// - ground witnesses
    /// - annotate witnesses
    struct Iteration
    {
        explicit Iteration(const ConstRuleWorkspace<LiftedTag>& cws, const Common& common);

        void clear() noexcept;

        /// Head updates
        PredicateHeadUpdateFamily<LiftedTag> head_updates;

        /// KCKP
        vefr::kckp::Workspace kckp_workspace;

        /// Hyperedge anchors
        urd::Store<urd::sequence<urd::data<vefr::kckp::Vertex>>> anchor_vertices;

        /// Heads of the current binding that the rule updates, of each mutable fact kind
        MutableFamily<HeadBindings> head_bindings;
    };

    struct Solve
    {
        Solve();

        void clear() noexcept;

#ifndef NDEBUG
        /// In debug mode, we accumulate all bindings to verify the correctness of delta-kckp
        urd::Store<urd::set<urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat>>> seen_bindings;
#endif

        ApplicabilityCache applicability_cache;

        /// Statistics
        RuleWorkerStatistics statistics;
    };

    struct Worker
    {
        explicit Worker(const ConstRuleWorkspace<LiftedTag>& cws, const Common& common);

        void clear() noexcept;

        formalism::Builder builder;
        urd::Store<urd::sequence<urd::index<formalism::Object>>, urd::flat> binding;

        Iteration iteration;
        Solve solve;
    };

    explicit RuleWorkspace(const ConstRuleWorkspace<LiftedTag>& cws);
    RuleWorkspace(const RuleWorkspace& other) = delete;
    RuleWorkspace& operator=(const RuleWorkspace& other) = delete;
    RuleWorkspace(RuleWorkspace&& other) = delete;
    RuleWorkspace& operator=(RuleWorkspace&& other) = delete;
    ~RuleWorkspace() = default;

    void clear() noexcept;

    Common common;

    urd::Store<urd::sequence<Worker>, urd::stable_refs> worker;
};

using LiftedRuleWorkerT = typename RuleWorkspace<LiftedTag>::Worker;

template<>
struct ConstRuleWorkspace<LiftedTag>
{
public:
    [[nodiscard]] auto rule() const noexcept { return m_rule; }

    [[nodiscard]] auto nullary_condition() const noexcept { return m_nullary_condition; }

    [[nodiscard]] auto conflicting_overapproximation_condition() const noexcept { return m_conflicting_overapproximation_condition; }

    [[nodiscard]] auto hyperedge_condition() const noexcept { return m_hyperedge_condition; }

    [[nodiscard]] const auto& static_consistency_graph() const noexcept { return m_static_consistency_graph; }

    /// Builds the rule's conditions in `repository` with `builder`, which the rules of a program share.
    ConstRuleWorkspace(formalism::RuleView<LiftedTag> rule_,
                       formalism::Builder& builder,
                       formalism::Repository& repository,
                       vefr::kckp::Graph compatibility_graph);

private:
    formalism::RuleView<LiftedTag> m_rule;
    formalism::RuleBodyView<GroundTag> m_nullary_condition;
    formalism::RuleBodyView<LiftedTag> m_unary_overapproximation_condition;
    formalism::RuleBodyView<LiftedTag> m_binary_overapproximation_condition;
    formalism::RuleBodyView<LiftedTag> m_conflicting_overapproximation_condition;
    formalism::RuleBodyView<LiftedTag> m_hyperedge_condition;

    StaticConsistencyGraph m_static_consistency_graph;
};

/**
 * Implementations
 */

inline bool supports_inner_parallelism() noexcept { return true; }

}

#endif
