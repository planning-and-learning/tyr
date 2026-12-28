// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "goal_relevance.hpp"

#include "causal_graph.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/binary_operator_view.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_value_view.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/function_view.hpp"
#include "tyr/formalism/literal_view.hpp"
#include "tyr/formalism/multi_operator_view.hpp"
#include "tyr/formalism/numeric_effect_view.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/axiom_view.hpp"
#include "tyr/formalism/planning/conditional_effect_view.hpp"
#include "tyr/formalism/planning/conjunctive_effect_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/durative_action_view.hpp"
#include "tyr/formalism/planning/fdr_context.hpp"
#include "tyr/formalism/planning/fdr_fact_view.hpp"
#include "tyr/formalism/planning/fdr_variable_view.hpp"
#include "tyr/formalism/planning/metric_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/timed_literal_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/formalism/unary_operator_view.hpp"
#include "tyr/formalism/variable_view.hpp"

#include <algorithm>
#include <boost/mp11/algorithm.hpp>
#include <boost/mp11/list.hpp>
#include <memory>
#include <optional>
#include <urd/elements/copy.hpp>
#include <urd/elements/equal_to.hpp>
#include <urd/elements/flat_containers.hpp>
#include <urd/elements/hash.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/maps/unordered_flat_map.hpp>
#include <urd/repr/sequences/flat_sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/unordered_flat_set.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <vefr/algorithms.hpp>
#include <yggdrasil/core/family.hpp>
#include <yggdrasil/formalism/copy.hpp>
#include <yggdrasil/formalism/row_view.hpp>

namespace tyr::planning
{
namespace
{
using Action = formalism::ActionView<GroundTag, DeterministicTag>;

/// What the goal of a task and its numeric effects, which are all kept, depend on.
class Relevance
{
public:
    explicit Relevance(formalism::TaskView<GroundTag> task)
    {
        const auto [graph, sources] = create_causal_graph(task);
        vefr::breadth_first_visit(graph, sources, Collect { &graph, &m_reached });
    }

    [[nodiscard]] bool contains(formalism::FDRVariableView<formalism::FluentTag> variable) const { return m_reached.contains(variable.index()); }

    [[nodiscard]] bool contains(formalism::AtomView<GroundTag, formalism::DerivedTag> atom) const { return m_reached.contains(atom.index()); }

    [[nodiscard]] bool contains(formalism::AxiomView<GroundTag> axiom) const { return contains(axiom.head()); }

    [[nodiscard]] bool contains(formalism::ActionVariantView<GroundTag> action) const { return m_reached.contains(std::get<Action>(action.variant()).index()); }

    /// Whether an effect changes something relevant, or counts.
    [[nodiscard]] bool contains(formalism::ConditionalEffectView<GroundTag> effect) const
    {
        auto relevant = counts(effect.effect());
        for_each_vertex_label(effect.effect(), [&](CausalVertexLabel label) { relevant = relevant || m_reached.contains(label); });
        return relevant;
    }

    /// A record of any other kind is only copied for a relevant one that refers to it.
    template<typename T, typename K>
    [[nodiscard]] bool contains(const urd::index_view<T, formalism::Repository, K>& /*record*/) const
    { return true; }

    [[nodiscard]] bool contains_all(formalism::TaskView<GroundTag> task) const
    {
        const auto relevant = [this](const auto element) { return contains(element); };
        return std::ranges::all_of(task.fluent_variables(), relevant) && std::ranges::all_of(task.derived_atoms(), relevant)
               && std::ranges::all_of(task.ground_actions(), relevant);
    }

private:
    /// Collects what the vertices that a search reaches stand for.
    struct Collect
    {
        const CausalGraph* graph;
        urd::Set<CausalVertexLabel>* reached;

        void discover_vertex(CausalVertexIndex vertex) const { reached->insert(graph->vertex_value(vertex)); }
    };

    urd::Set<CausalVertexLabel> m_reached;
};

/// The key of each copied record of kind T, by the key of the record.
template<typename T>
using CopiedKeys = urd::Map<urd::key_t<T>, urd::key_t<T>>;

/// Those of every kind.
using RecordTypes = boost::mp11::mp_append<formalism::BuilderTypes, boost::mp11::mp_transform<ygg::Relation, formalism::RelationRepositoryTypes>>;
template<typename... Ts>
using CopiedKeysFamily = ygg::Family<CopiedKeys, Ts...>;
using Copies = boost::mp11::mp_apply<CopiedKeysFamily, RecordTypes>;

/// Copies the relevant part of a ground task into a repository of its own: records by their fields (urd::build_from), each
/// once. The copy of an irrelevant record is none, which the lists that may hold one drop.
class RelevantTaskCopier
{
public:
    RelevantTaskCopier(const Relevance& relevance, const formalism::Repository& domain_repository) :
        m_relevance(relevance),
        m_repository(std::make_shared<formalism::Repository>(&domain_repository))
    {
    }

    GoalRelevantTask copy_task(formalism::TaskView<GroundTag> task)
    {
        // The variables first, so that they are numbered from 0. A variable's copy keeps the order of its atoms, hence the
        // values of its facts.
        auto& fluent_atoms = m_copies.get<formalism::Atom<GroundTag, formalism::FluentTag>>();
        auto groups = urd::Sequence<formalism::AtomViewList<GroundTag, formalism::FluentTag>> {};
        for (const auto variable : task.fluent_variables())
            if (m_relevance.contains(variable))
                for (auto& group = groups.emplace_back(); const auto atom : variable.atoms())
                    group.push_back(m_repository->view(copy(atom)));
            else
                for (const auto atom : variable.atoms())
                    fluent_atoms.emplace(atom.index(), decltype(atom.index()) {});
        auto fdr_context = std::make_shared<formalism::FDRContext>(groups, m_repository);
        return GoalRelevantTask { m_repository->view(copy(task)), m_repository, std::move(fdr_context) };
    }

private:
    /// The key of a record's copy, none where the record is irrelevant.
    template<typename T, typename K>
    K copy(const urd::index_view<T, formalism::Repository, K>& record)
    {
        auto& copies = m_copies.template get<T>();
        if (const auto it = copies.find(record.index()); it != copies.end())
            return it->second;
        const auto key = m_relevance.contains(record) ? copy_fields(record) : K {};
        copies.emplace(record.index(), key);
        return key;
    }

    template<typename T, typename K>
    K copy_fields(const urd::index_view<T, formalism::Repository, K>& record)
    {
        auto copied = formalism::checkout<T>(m_builder);
        urd::build_from(record, *copied, [this](const auto& child) { return this->copy(child); });
        if constexpr (std::same_as<T, urd::List<formalism::FDRFact<formalism::FluentTag>>>)
            drop_none(copied->elements);
        else if constexpr (std::same_as<T, formalism::Action<GroundTag, DeterministicTag>>)
            drop_none(copied->effects);
        else if constexpr (std::same_as<T, formalism::Task<GroundTag>>)
        {
            drop_none(copied->fluent_atoms);
            drop_none(copied->derived_atoms);
            drop_none(copied->fluent_variables);
            drop_none(copied->fluent_facts);
            drop_none(copied->ground_actions);
            drop_none(copied->ground_axioms);
        }
        return m_repository->insert(*copied, m_builder).first.index();
    }

    /// A relation is not copied by its fields.
    template<typename F, typename K>
    K copy_fields(const urd::index_view<ygg::Relation<F>, formalism::Repository, K>& relation)
    { return urd::copy(relation, *m_repository, m_builder).index(); }

    template<typename T, typename C, typename K>
    static void drop_none(urd::Sequence<urd::basic_child<T, C, K>>& children)
    {
        erase_if(children, [](const auto& child) { return std::get<K>(child).is_none(); });
    }

    static void drop_none(urd::Sequence<urd::data<formalism::FDRFact<formalism::FluentTag>>>& facts)
    {
        erase_if(facts, [](const auto& fact) { return fact.variable.is_none(); });
    }

    const Relevance& m_relevance;
    std::shared_ptr<formalism::Repository> m_repository;
    formalism::Builder m_builder;
    Copies m_copies;
};
}

std::optional<GoalRelevantTask> restrict_to_goal_relevant(formalism::TaskView<GroundTag> task, const formalism::Repository& domain_repository)
{
    if (!task.timed_literals().empty() || !task.initial_outcomes().empty() || task.goal_reward().has_value()
        || task.direction() == formalism::OptimizationDirection::Maximize
        || !std::ranges::all_of(task.ground_actions(), [](const auto element) { return std::holds_alternative<Action>(element.variant()); }))
        return std::nullopt;
    const auto relevance = Relevance(task);
    if (relevance.contains_all(task))
        return std::nullopt;
    return RelevantTaskCopier(relevance, domain_repository).copy_task(task);
}

}
