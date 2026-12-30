// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/landmarks.hpp"

#include "heuristics/heuristic.hpp"
#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "tyr/planning/programs/rpg.hpp"

#include <algorithm>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

namespace tyr::tests
{
namespace
{
using Literals = std::set<std::string>;
/// Each landmark with those that hold directly before it first does.
using Landmarks = std::map<std::string, Literals>;

template<TaskKind Kind>
std::optional<Landmarks> compute_landmarks(const HeuristicContext<Kind>& context, bool positive_normal_form)
{
    const auto node = owned_initial_node(*context.state_repository, *context.axiom_evaluator);
    const auto program = tyr::planning::RPGProgram<Kind>::create(context.task, tyr::CostMode::UNIT, true, positive_normal_form);
    const auto graph = tyr::planning::compute_fact_landmarks<Kind>(program, built_state(node));
    if (!graph)
        return std::nullopt;
    const auto name = [&](const auto vertex)
    { return std::visit([](const auto& literal) { return fmt::format("{}", literal); }, graph->vertex_value(vertex)); };
    auto result = Landmarks {};
    for (const auto vertex : graph->vertices())
    {
        auto before = Literals {};
        for (const auto other : graph->in_neighbours(vertex))
            before.insert(name(other));
        EXPECT_TRUE(result.emplace(name(vertex), std::move(before)).second);
    }
    return result;
}

/// The delete relaxation of a ground task, for landmarks by their definition. In positive normal form, it keeps negated and derived
/// conditions: a derived atom does not hold where all of its axioms fail, each "@fails" fact standing for one.
class Relaxation
{
public:
    Relaxation(formalism::TaskView<GroundTag> task, bool positive_normal_form) : m_positive_normal_form(positive_normal_form)
    {
        for (const auto fact : task.fluent_facts())
            if (const auto atom = fact.atom())
                m_initial.insert(fmt::format("{}", *atom));
        insert_condition(task.goal(), m_goal);
        for (const auto action : task.ground_actions())
            formalism::for_each_effect(action,
                                       [&](const auto effect, const auto& /*path*/)
                                       {
                                           auto rule = Rule {};
                                           insert_condition(formalism::condition_of(action), rule.preconditions);
                                           insert_condition(effect.condition(), rule.preconditions);
                                           insert_effect(effect.effect(), rule.adds);
                                           m_rules.push_back(std::move(rule));
                                       });
        if (positive_normal_form)
            insert_axioms(task);
    }

    /// What is reachable if `removed` never holds.
    [[nodiscard]] Literals reachable(const std::string& removed = {}) const
    {
        auto result = m_initial;
        result.erase(removed);
        for (auto changed = true; changed;)
        {
            changed = false;
            for (const auto& rule : m_rules)
                if (std::ranges::includes(result, rule.preconditions))
                    for (const auto& literal : rule.adds)
                        if (literal != removed)
                            changed |= result.insert(literal).second;
        }
        return result;
    }

    [[nodiscard]] std::optional<Landmarks> landmarks() const
    {
        const auto all = reachable();
        if (!std::ranges::includes(all, m_goal))
            return std::nullopt;
        auto result = Landmarks {};
        for (const auto& literal : all)
            if (!is_auxiliary(literal))
                if (const auto others = reachable(literal); !std::ranges::includes(others, m_goal))
                    result.emplace(literal, m_initial.contains(literal) ? Literals {} : directly_before(literal, others));
        return result;
    }

private:
    struct Rule
    {
        Literals preconditions;
        Literals adds;
    };

    static bool is_auxiliary(const std::string& literal) { return literal.starts_with('@'); }

    static std::string negation(const auto& atom) { return fmt::format("(not {})", atom); }

    /// The negation of a fluent atom, which holds initially where the atom does not.
    std::string fluent_negation(const auto& atom)
    {
        auto result = negation(atom);
        if (!m_initial.contains(fmt::format("{}", atom)))
            m_initial.insert(result);
        return result;
    }

    void insert_condition(const auto& condition, Literals& literals)
    {
        for (const auto fact : condition.facts(formalism::PositiveTag {}))
            if (const auto atom = fact.atom())
                literals.insert(fmt::format("{}", *atom));
            else if (m_positive_normal_form)
                for (const auto other : fact.variable().atoms())
                    literals.insert(fluent_negation(other));
        if (!m_positive_normal_form)
            return;
        for (const auto fact : condition.facts(formalism::NegativeTag {}))
            if (const auto atom = fact.atom())
                literals.insert(fluent_negation(*atom));
        for (const auto literal : condition.literals(formalism::DerivedTag {}))
            literals.insert(fmt::format("{}", literal));
    }

    /// A fact also falsifies the other atoms of its variable.
    void insert_effect(const auto& effect, Literals& literals)
    {
        for (const auto fact : effect.add_facts())
        {
            if (const auto atom = fact.atom())
                literals.insert(fmt::format("{}", *atom));
            if (m_positive_normal_form)
                for (const auto other : fact.variable().atoms())
                    if (other.index() != fact.atom_index())
                        literals.insert(fluent_negation(other));
        }
        if (m_positive_normal_form)
            for (const auto fact : effect.del_facts())
                if (const auto atom = fact.atom())
                    literals.insert(fluent_negation(*atom));
    }

    void insert_axioms(formalism::TaskView<GroundTag> task)
    {
        auto static_atoms = Literals {};
        for (const auto atom : task.static_atoms())
            static_atoms.insert(fmt::format("{}", atom));
        const auto holds = [&](const auto literal) { return static_atoms.contains(fmt::format("{}", literal.atom())) == literal.polarity(); };

        // The derived atoms that each one's axioms depend on.
        auto dependencies = std::map<std::string, Literals> {};
        for (const auto axiom : task.ground_axioms())
            for (const auto literal : axiom.body().literals(formalism::DerivedTag {}))
                dependencies[fmt::format("{}", axiom.head())].insert(fmt::format("{}", literal.atom()));
        for (auto changed = true; changed;)
        {
            changed = false;
            for (auto& [atom, others] : dependencies)
                for (const auto& other : Literals(others))
                    if (const auto it = dependencies.find(other); it != dependencies.end())
                        for (const auto& next : Literals(it->second))
                            changed |= others.insert(next).second;
        }

        auto failures = std::map<std::string, Literals> {};
        for (const auto atom : task.atoms(formalism::DerivedTag {}))
            failures[fmt::format("{}", atom)];
        for (const auto axiom : task.ground_axioms())
        {
            const auto head = fmt::format("{}", axiom.head());
            const auto body = axiom.body();
            auto rule = Rule { {}, { head } };
            insert_condition(body, rule.preconditions);
            const auto statics = body.literals(formalism::StaticTag {});
            const auto failure = fmt::format("@fails {} {}", failures[head].size(), head);
            failures[head].insert(failure);
            const auto is_recursive = [&](const auto literal)
            {
                const auto it = dependencies.find(fmt::format("{}", literal.atom()));
                return fmt::format("{}", literal.atom()) == head || (it != dependencies.end() && it->second.contains(head));
            };
            if (!std::ranges::all_of(statics, holds) || !body.numeric_constraints().empty()
                || std::ranges::any_of(body.literals(formalism::DerivedTag {}), is_recursive))
                m_rules.push_back({ {}, { failure } });
            else
                for (const auto& condition : rule.preconditions)
                    m_rules.push_back({ { opposite(condition) }, { failure } });
            if (std::ranges::all_of(statics, holds))
                m_rules.push_back(std::move(rule));
        }
        for (const auto& [atom, facts] : failures)
            m_rules.push_back({ facts, { negation(atom) } });
    }

    /// The literal's negation, which holds initially where the literal is a fluent atom that does not.
    std::string opposite(const std::string& literal)
    {
        static const auto prefix = std::string("(not ");
        if (literal.starts_with(prefix))
            return literal.substr(prefix.size(), literal.size() - prefix.size() - 1);
        return negation(literal);
    }

    /// The preconditions that all rules have in common that can be the first to add the literal, an auxiliary one standing for those of
    /// its own rules.
    [[nodiscard]] Literals directly_before(const std::string& literal, const Literals& reachable_without) const
    {
        auto result = std::optional<Literals> {};
        for (const auto& rule : m_rules)
        {
            if (!rule.adds.contains(literal) || !std::ranges::includes(reachable_without, rule.preconditions))
                continue;
            auto preconditions = Literals {};
            for (const auto& precondition : rule.preconditions)
                if (is_auxiliary(precondition))
                    preconditions.merge(directly_before(precondition, reachable_without));
                else
                    preconditions.insert(precondition);
            if (!result)
                result = preconditions;
            std::erase_if(*result, [&](const auto& precondition) { return !preconditions.contains(precondition); });
        }
        return result.value_or(Literals {});
    }

    bool m_positive_normal_form;
    Literals m_initial;
    Literals m_goal;
    std::vector<Rule> m_rules;
};

void expect_landmarks_of_the_relaxation(const std::filesystem::path& domain_file, const std::filesystem::path& task_file)
{
    const auto ground = create_heuristic_context<GroundTag>(domain_file, task_file);
    for (const auto positive_normal_form : { false, true })
        EXPECT_EQ(compute_landmarks(ground, positive_normal_form), Relaxation(ground.task->task(), positive_normal_form).landmarks())
            << "positive normal form: " << positive_normal_form;
}

class TyrPlanningFactLandmarksFixture : public testing::TestWithParam<HeuristicCase>
{
};

TEST_P(TyrPlanningFactLandmarksFixture, AreTheRelaxationsByDefinition)
{
    const auto& test_case = GetParam();
    // The cases of LM-cut: those of temporal tasks, which neither takes, have no configuration.
    if (test_case.configs.empty())
        GTEST_SKIP() << "a temporal task";
    expect_landmarks_of_the_relaxation(test_case.domain_file, test_case.task_file);

    // The invariants remove ground actions that the lifted task keeps, so that a ground task can have more landmarks.
    const auto lifted = create_heuristic_context<LiftedTag>(test_case.domain_file, test_case.task_file);
    const auto without_invariants = lifted.task->instantiate_ground_task({ .disable_invariant_synthesis = true, .disable_goal_relevance = true }).task;
    EXPECT_EQ(compute_landmarks(lifted, false), Relaxation(without_invariants->task(), false).landmarks());
}

class TyrPlanningNegatedAndDerivedLandmarksFixture : public testing::TestWithParam<std::string>
{
protected:
    static std::filesystem::path file(const std::string& name)
    { return ygg::common::root_path() / "tests/support/data/planning/heuristics/positive_normal_form" / (name + ".pddl"); }
};

TEST_P(TyrPlanningNegatedAndDerivedLandmarksFixture, AreTheRelaxationsByDefinition) { expect_landmarks_of_the_relaxation(file("domain"), file(GetParam())); }

INSTANTIATE_TEST_SUITE_P(Problems,
                         TyrPlanningNegatedAndDerivedLandmarksFixture,
                         testing::Values("negated_fluent", "negated_derived", "derived_goal", "recursive_axioms"),
                         [](const auto& test) { return test.param; });

INSTANTIATE_TEST_SUITE_P(LMCutCases,
                         TyrPlanningFactLandmarksFixture,
                         testing::ValuesIn(load_cases("tests/support/data/planning/heuristics/ground/lmcut.json")),
                         [](const auto& test) { return test.param.name; });

}
}
