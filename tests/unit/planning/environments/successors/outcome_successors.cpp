// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/parser.hpp"
#include "tyr/formalism/planning/requirements.hpp"
#include "tyr/formalism/planning/action_variant_view.hpp"
#include "tyr/formalism/planning/action_view.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/environments/deterministic/environment.hpp"
#include "tyr/planning/environments/general/environment.hpp"
#include "tyr/planning/environments/general/successors/successor_view.hpp"
#include "tyr/planning/environments/successors/environment.hpp"
#include "tyr/planning/environments/successors/successor_view.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/successor_generator_concepts.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <tuple>
#include <urd/elements/pack.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/view.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <utility>
#include <variant>
#include <yggdrasil/execution/onetbb.hpp>

namespace tyr::tests::planning_outcome_successors
{
namespace
{
std::filesystem::path benchmark(const std::string& family, const std::string& domain)
{ return std::filesystem::path(BENCHMARKS_DIR) / family / "tests" / domain; }

/// A successor in a form to compare ground and lifted ones by: its label (action name and objects) and, per
/// distribution, its number of outcomes and the sum of their probabilities.
struct Summary
{
    std::string label;
    urd::Store<urd::sequence<std::pair<std::size_t, double>>> distributions;

    auto operator<=>(const Summary&) const = default;
};

/// The distributions of a successor of the general environment (a view of one of its kinds): each one's number of outcomes
/// and the sum of their probabilities.
template<TaskKind Kind, typename View>
urd::Store<urd::sequence<std::pair<std::size_t, double>>> distributions_of(const View& successor)
{
    using T = typename urd::view_kind<View>::type;
    auto result = urd::Store<urd::sequence<std::pair<std::size_t, double>>> {};
    if constexpr (std::same_as<T, planning::Successor<tyr::DeterministicTag, Kind>>)
    {
        result.emplace_back(1, 1.0);
    }
    else if constexpr (std::same_as<T, planning::Successor<tyr::NondeterministicTag, Kind>>)
    {
        for ([[maybe_unused]] const auto outcome : successor.outcomes())
            result.emplace_back(1, 1.0);
    }
    else if constexpr (std::same_as<T, planning::Successor<tyr::ProbabilisticTag, Kind>>)
    {
        auto sum = 0.0;
        for (const auto outcome : successor.outcomes())
            sum += outcome.probability();
        result.emplace_back(successor.outcomes().size(), sum);
    }
    else
    {
        for (const auto distribution : successor.distributions())
        {
            auto sum = 0.0;
            for (const auto outcome : distribution.outcomes())
                sum += outcome.probability();
            result.emplace_back(distribution.outcomes().size(), sum);
        }
    }
    return result;
}

/// The summaries of the successors of the task's initial state.
template<TaskKind Kind>
urd::Store<urd::sequence<Summary>> initial_successors(const planning::TaskPtr<Kind>& task)
{
    auto execution_context = ygg::ExecutionContext::create(1);
    auto axiom_evaluator = planning::AxiomEvaluator<Kind>::create(task, execution_context);
    auto state_repository = planning::StateRepository<Kind>::create(task);
    auto generator = planning::SuccessorGenerator<Kind>::create(task, execution_context);
    auto environment = planning::Environment<tyr::GeneralTag, Kind>(generator, state_repository, axiom_evaluator);
    const auto initial_node = state_repository->initial_node(*axiom_evaluator);

    auto result = urd::Store<urd::sequence<Summary>> {};
    const auto summarize = [&](const auto& successor)
    {
        auto summary = Summary { "advance", {} };
        planning::visit_transition(
            successor.label(),
            [&]<typename V>(const V& transition)
            {
                if constexpr (std::same_as<typename urd::view_kind<V>::type, planning::ActionTransition>)
                    urd::visit_view(transition.binding(),
                                    [&](const auto& row)
                                    {
                                        // Its relation in whichever form the row holds it; its objects through the row's repository.
                                        urd::visit_view(row.relation(),
                                                        [&](const auto& relation)
                                                        {
                                                            summary.label = relation.name().str();
                                                            for (std::size_t column = 0; column < relation.arity(); ++column)
                                                                summary.label +=
                                                                    " "
                                                                    + urd::resolve(row.template get<urd::index<formalism::Object>>(column), row.context()).name().str();
                                                        });
                                    });
            });
        summary.distributions = distributions_of<Kind>(successor);
        std::ranges::sort(summary.distributions);
        result.push_back(std::move(summary));
        return true;
    };
    environment.for_each_successor(initial_node,
                                   [&]<typename S>(S& successor)
                                   {
                                       // After the steps (its states closed and registered), the same successor.
                                       const auto built = summarize(urd::resolve(std::as_const(successor), std::as_const(*state_repository)));
                                       state_repository->find(successor);
                                       axiom_evaluator->extend(successor, *state_repository);
                                       EXPECT_TRUE(generator->applicable(successor, *state_repository));
                                       const auto interned = state_repository->insert(successor);
                                       summarize(urd::resolve(interned, std::as_const(*state_repository)));
                                       EXPECT_EQ(result[result.size() - 2], result.back());
                                       result.pop_back();
                                       return built;
                                   });
    std::ranges::sort(result);
    return result;
}

/// The successors of the initial state of a task, lifted and ground (which must agree). Lifted successor generation keeps
/// to action bindings: it grounds no action.
urd::Store<urd::sequence<Summary>> both_successors(formalism::PlanningTask<LiftedTag> formalism_task)
{
    const auto lifted = planning::Task<LiftedTag>::create(std::move(formalism_task));
    const auto execution_context = ygg::ExecutionContext::create(1);
    const auto ground = lifted->instantiate_ground_task(*execution_context).task;
    EXPECT_TRUE(ground);
    const auto ground_actions_before = lifted->repository()->template size<formalism::ActionVariant<GroundTag>>();
    const auto result = initial_successors<LiftedTag>(lifted);
    EXPECT_EQ(lifted->repository()->template size<formalism::ActionVariant<GroundTag>>(), ground_actions_before);
    if (ground)
    {
        EXPECT_EQ(initial_successors<GroundTag>(ground), result);
    }
    return result;
}

urd::Store<urd::sequence<Summary>> benchmark_successors(const std::string& family, const std::string& name)
{
    const auto domain = benchmark(family, name);
    auto parser = formalism::Parser(domain / "domain.pddl");
    return both_successors(parser.parse_task(domain / "test-1.pddl"));
}

void expect_distributions_sum_to_one(const urd::Store<urd::sequence<Summary>>& successors)
{
    for (const auto& successor : successors)
        for (const auto& [size, sum] : successor.distributions)
        {
            EXPECT_GT(size, 0) << successor.label;
            EXPECT_NEAR(sum, 1.0, 1e-9) << successor.label;
        }
}

/// A oneof yields one distribution per outcome (each of one outcome); a deterministic action one of one.
TEST(TyrTests, OutcomeSuccessorsOfOneOfEffects)
{
    const auto successors = benchmark_successors("nondeterministic", "ipc2008-faults");
    ASSERT_FALSE(successors.empty());
    expect_distributions_sum_to_one(successors);
    auto oneofs = std::size_t { 0 };
    for (const auto& successor : successors)
    {
        for (const auto& [size, sum] : successor.distributions)
            EXPECT_EQ(size, 1) << successor.label;
        oneofs += successor.distributions.size() > 1 ? 1 : 0;
    }
    EXPECT_GT(oneofs, 0);
}

/// A probabilistic effect yields one distribution over its outcomes.
TEST(TyrTests, OutcomeSuccessorsOfProbabilisticEffects)
{
    const auto successors = benchmark_successors("probabilistic", "ippc2004-bw-nc-pc-nr");
    ASSERT_FALSE(successors.empty());
    expect_distributions_sum_to_one(successors);
    auto chances = std::size_t { 0 };
    for (const auto& successor : successors)
    {
        EXPECT_EQ(successor.distributions.size(), 1) << successor.label;
        chances += successor.distributions.front().first > 1 ? 1 : 0;
    }
    EXPECT_GT(chances, 0);
}

constexpr const char* mixed_domain = "mixed/domain.pddl";  // under task_fixture

constexpr const char* mixed_problem = "mixed/mixed-1.pddl";  // under task_fixture

/// Nested choices of both kinds flatten into a set of distributions: the first outcome is one distribution (0.3 / 0.7);
/// the second has, per block, a probabilistic effect whose nonempty outcome is a oneof (two strategies each), the blocks
/// independent: 2 x 2 distributions of 4 joint outcomes each, some of them merged (equal states).
TEST(TyrTests, OutcomeSuccessorsOfNestedChoices)
{
    auto parser = formalism::Parser(task_fixture(mixed_domain));
    const auto successors = both_successors(parser.parse_task(task_fixture(mixed_problem)));
    ASSERT_EQ(successors.size(), 2);
    expect_distributions_sum_to_one(successors);
    for (const auto& successor : successors)
    {
        EXPECT_EQ(successor.distributions.size(), 5) << successor.label;
        // The first outcome's distribution: two outcomes.
        EXPECT_TRUE(std::ranges::any_of(successor.distributions, [](const auto& distribution) { return distribution.first == 2; }));
    }
}

/// Whether environment E gives the task its successors (its constructor does not throw).
template<tyr::EnvironmentTag E>
bool fits(const planning::TaskPtr<LiftedTag>& task)
{
    const auto execution_context = ygg::ExecutionContext::create(1);
    try
    {
        static_cast<void>(planning::Environment<E, LiftedTag>(planning::SuccessorGenerator<LiftedTag>::create(task, execution_context),
                                                              planning::StateRepository<LiftedTag>::create(task),
                                                              planning::AxiomEvaluator<LiftedTag>::create(task, execution_context)));
        return true;
    }
    catch (const std::invalid_argument&)
    {
        return false;
    }
}

planning::TaskPtr<LiftedTag> benchmark_task(const std::string& family, const std::string& name)
{
    const auto domain = benchmark(family, name);
    auto parser = formalism::Parser(domain / "domain.pddl");
    return planning::Task<LiftedTag>::create(parser.parse_task(domain / "test-1.pddl"));
}

/// An environment gives a task its successors where nature does no more than the environment models: a oneof needs an
/// adversary, a probabilistic effect chance, both together an adversary and chance.
TEST(TyrTests, EnvironmentsFollowATasksEffects)
{
    const auto oneof = benchmark_task("nondeterministic", "ipc2008-faults");
    EXPECT_TRUE(formalism::has_oneof(oneof->task()));
    EXPECT_FALSE(formalism::is_probabilistic(oneof->task()));
    EXPECT_FALSE(fits<tyr::DeterministicTag>(oneof));
    EXPECT_TRUE(fits<tyr::NondeterministicTag>(oneof));
    EXPECT_FALSE(fits<tyr::ProbabilisticTag>(oneof));
    EXPECT_TRUE(fits<tyr::GeneralTag>(oneof));

    const auto probabilistic = benchmark_task("probabilistic", "ippc2004-bw-nc-pc-nr");
    EXPECT_FALSE(formalism::has_oneof(probabilistic->task()));
    EXPECT_TRUE(formalism::is_probabilistic(probabilistic->task()));
    EXPECT_FALSE(fits<tyr::DeterministicTag>(probabilistic));
    EXPECT_FALSE(fits<tyr::NondeterministicTag>(probabilistic));
    EXPECT_TRUE(fits<tyr::ProbabilisticTag>(probabilistic));
    EXPECT_TRUE(fits<tyr::GeneralTag>(probabilistic));

    auto parser = formalism::Parser(task_fixture(mixed_domain));
    const auto mixed = planning::Task<LiftedTag>::create(parser.parse_task(task_fixture(mixed_problem)));
    EXPECT_TRUE(formalism::has_oneof(mixed->task()));
    EXPECT_TRUE(formalism::is_probabilistic(mixed->task()));
    EXPECT_FALSE(fits<tyr::DeterministicTag>(mixed));
    EXPECT_FALSE(fits<tyr::NondeterministicTag>(mixed));
    EXPECT_FALSE(fits<tyr::ProbabilisticTag>(mixed));
    EXPECT_TRUE(fits<tyr::GeneralTag>(mixed));

    const auto classical = benchmark_task("classical", "gripper");
    EXPECT_FALSE(formalism::has_oneof(classical->task()) || formalism::is_probabilistic(classical->task()) || formalism::is_temporal(classical->task()));
    EXPECT_TRUE(fits<tyr::DeterministicTag>(classical));
    EXPECT_TRUE(fits<tyr::NondeterministicTag>(classical));
    EXPECT_TRUE(fits<tyr::ProbabilisticTag>(classical));
    EXPECT_TRUE(fits<tyr::GeneralTag>(classical));
}

/// The planning objects of a task, and its initial node.
template<TaskKind Kind>
struct Components
{
    ygg::ExecutionContextPtr execution_context;
    planning::AxiomEvaluatorPtr<Kind> axiom_evaluator;
    planning::StateRepositoryPtr<Kind> state_repository;
    planning::SuccessorGeneratorPtr<Kind> generator;
    planning::OwnedNodeBuilderView<Kind> initial_node;

    explicit Components(const planning::TaskPtr<Kind>& task) :
        execution_context(ygg::ExecutionContext::create(1)),
        axiom_evaluator(planning::AxiomEvaluator<Kind>::create(task, execution_context)),
        state_repository(planning::StateRepository<Kind>::create(task)),
        generator(planning::SuccessorGenerator<Kind>::create(task, execution_context)),
        initial_node(state_repository->initial_node(*axiom_evaluator))
    {
    }

    /// Environment E over them.
    template<tyr::EnvironmentTag E>
    [[nodiscard]] planning::Environment<E, Kind> environment() const
    { return planning::Environment<E, Kind>(generator, state_repository, axiom_evaluator); }
};

/// The registered states of the successors of a classical task's initial node agree across the environments: a
/// deterministic successor state per transition, one outcome under an adversary or chance alone, and in the general
/// environment one distribution of one outcome. The enumeration's options prune, arrange and stop.
template<TaskKind Kind>
void expect_environments_agree(const planning::TaskPtr<Kind>& task)
{
    auto c = Components<Kind>(task);
    using StateIndex = urd::index<planning::State<Kind>>;
    auto deterministic_environment = c.template environment<tyr::DeterministicTag>();

    auto deterministic = urd::Store<urd::sequence<StateIndex>> {};
    const auto keep_state = [&](planning::SuccessorBuilder<tyr::DeterministicTag, Kind>& successor)
    {
        EXPECT_TRUE(planning::visit_transition(planning::TransitionLabel<Kind>(&urd::built(successor.label), c.state_repository.get()),
                                               []<typename V>(const V&) { return std::same_as<typename urd::view_kind<V>::type, planning::ActionTransition>; }));
        c.state_repository->find(successor);
        c.axiom_evaluator->extend(successor, *c.state_repository);
        EXPECT_TRUE(c.generator->applicable(successor, *c.state_repository));
        const auto labeled = c.state_repository->insert(successor);
        deterministic.push_back(urd::built(urd::built(labeled.node).state).index);
    };
    EXPECT_TRUE(deterministic_environment.for_each_successor(c.initial_node, keep_state));
    ASSERT_GT(deterministic.size(), 1);
    const auto all = deterministic;

    // Every step at once: successors, their states registered and their labels interned, or (without interning)
    // closed under the axioms only.
    auto kept = urd::Store<urd::sequence<StateIndex>> {};
    for (const auto& labeled : deterministic_environment.successors(c.initial_node))
        kept.push_back(labeled.node().state().unpack().pack().index());
    EXPECT_EQ(kept, all);
    const auto built = deterministic_environment.successors(c.initial_node, false);
    EXPECT_EQ(built.size(), all.size());
    for (const auto& labeled : built)
        EXPECT_TRUE(labeled.node().state().unpack().pack().index().is_none());

    // accept prunes by label, before a successor is generated.
    auto options = planning::SuccessorOptions<Kind> {};
    options.accept = [](planning::ActionBindingView<Kind> /*binding*/) { return false; };
    deterministic.clear();
    EXPECT_TRUE(deterministic_environment.for_each_successor(c.initial_node, keep_state, options));
    EXPECT_TRUE(deterministic.empty());

    // arrange sees every label and leaves the positions to generate, in order: here the transitions in reverse.
    options = planning::SuccessorOptions<Kind> {};
    auto labels_seen = std::size_t { 0 };
    options.arrange = [&](std::span<const planning::TransitionLabel<Kind>> labels, urd::Store<urd::sequence<std::size_t>>& order)
    {
        labels_seen = labels.size();
        std::ranges::reverse(order);
    };
    deterministic.clear();
    EXPECT_TRUE(deterministic_environment.for_each_successor(c.initial_node, keep_state, options));
    EXPECT_EQ(labels_seen, all.size());
    EXPECT_TRUE(std::ranges::equal(deterministic, all | std::views::reverse));

    // An arrangement that keeps one generates one.
    options.arrange = [](std::span<const planning::TransitionLabel<Kind>> /*labels*/, urd::Store<urd::sequence<std::size_t>>& order) { order.resize(1); };
    deterministic.clear();
    EXPECT_TRUE(deterministic_environment.for_each_successor(c.initial_node, keep_state, options));
    EXPECT_EQ(deterministic, urd::Store<urd::sequence<StateIndex>> { all.front() });

    // stop ends the enumeration; so does a callback that returns false.
    options = planning::SuccessorOptions<Kind> {};
    options.stop = [] { return true; };
    deterministic.clear();
    EXPECT_FALSE(deterministic_environment.for_each_successor(c.initial_node, keep_state, options));
    EXPECT_TRUE(deterministic.empty());
    auto visited = std::size_t { 0 };
    EXPECT_FALSE(deterministic_environment.for_each_successor(c.initial_node,
                                                              [&](planning::SuccessorBuilder<tyr::DeterministicTag, Kind>& /*successor*/)
                                                              {
                                                                  ++visited;
                                                                  return false;
                                                              }));
    EXPECT_EQ(visited, 1);

    // The general environment: each successor deterministic (one distribution of one outcome), registered by the steps.
    auto general = urd::Store<urd::sequence<StateIndex>> {};
    EXPECT_TRUE(c.template environment<tyr::GeneralTag>().for_each_successor(c.initial_node,
                                                                             [&]<typename S>(S& successor)
                                                                             {
                                                                                 if constexpr (std::same_as<S, planning::SuccessorBuilder<tyr::DeterministicTag, Kind>>)
                                                                                 {
                                                                                     c.state_repository->find(successor);
                                                                                     c.axiom_evaluator->extend(successor, *c.state_repository);
                                                                                     EXPECT_TRUE(c.generator->applicable(successor, *c.state_repository));
                                                                                     const auto interned = c.state_repository->insert(successor);
                                                                                     general.push_back(urd::built(urd::built(interned.node).state).index);
                                                                                 }
                                                                                 else
                                                                                 {
                                                                                     ADD_FAILURE() << "a successor that is not deterministic";
                                                                                 }
                                                                             }));
    EXPECT_EQ(general, all);

    // An adversary or chance alone: one outcome.
    const auto outcome_states = [&]<planning::OutcomeEnvironment E>(E /*environment*/)
    {
        auto states = urd::Store<urd::sequence<StateIndex>> {};
        for (const auto& successor : c.template environment<E>().successors(c.initial_node))
        {
            EXPECT_EQ(successor.outcomes().size(), 1);
            states.push_back(successor.outcomes()[0].node().state().unpack().pack().index());
        }
        return states;
    };
    EXPECT_EQ(outcome_states(tyr::NondeterministicTag {}), all);
    EXPECT_EQ(outcome_states(tyr::ProbabilisticTag {}), all);

    // A node whose state is interned (kept by its key: keyed_node) has the successors of the node whose state is built:
    // the generator and the steps unpack it. In a repository of its own, so that every step runs (the lookup misses, the
    // axioms close, registering stores a state by its parent).
    {
        auto d = Components<Kind>(task);
        auto interned = planning::keyed_node<Kind>(d.initial_node);
        ASSERT_TRUE(std::holds_alternative<urd::key<planning::State<Kind>>>(interned.state));
        const auto node = planning::NodeBuilderView<Kind>(&interned, d.state_repository.get());

        auto registered = urd::Store<urd::sequence<StateIndex>> {};
        EXPECT_TRUE(d.template environment<tyr::DeterministicTag>().for_each_successor(
            node,
            [&](planning::SuccessorBuilder<tyr::DeterministicTag, Kind>& successor)
            {
                d.state_repository->find(successor);
                d.axiom_evaluator->extend(successor, *d.state_repository);
                registered.push_back(urd::built(urd::built(d.state_repository->insert(successor).node).state).index);
            }));
        EXPECT_EQ(registered, all);

        auto drawn = urd::Store<urd::sequence<StateIndex>> {};
        const auto successors = d.template environment<tyr::GeneralTag>().successors(node);
        EXPECT_TRUE(successors.nondeterministic.empty() && successors.probabilistic.empty() && successors.general.empty());
        for (const auto& successor : successors.deterministic)
            drawn.push_back(successor.node().state().unpack().pack().index());
        EXPECT_EQ(drawn, all);
    }
}

TEST(TyrTests, SuccessorsOfAClassicalTaskAgreeAcrossEnvironments)
{
    const auto lifted = benchmark_task("classical", "gripper");
    expect_environments_agree<LiftedTag>(lifted);
    const auto execution_context = ygg::ExecutionContext::create(1);
    const auto ground = lifted->instantiate_ground_task(*execution_context).task;
    ASSERT_TRUE(ground);
    expect_environments_agree<GroundTag>(ground);
}

/// The number of outcomes of each successor of the task's initial node in an environment whose successors hold them, and
/// the sum of their probabilities where chance draws them (their count where an adversary picks).
template<planning::OutcomeEnvironment E, TaskKind Kind>
urd::Store<urd::sequence<std::pair<std::size_t, double>>> outcome_counts(const planning::TaskPtr<Kind>& task)
{
    auto c = Components<Kind>(task);
    auto result = urd::Store<urd::sequence<std::pair<std::size_t, double>>> {};
    for (const auto& successor : c.template environment<E>().successors(c.initial_node))
    {
        auto total = 0.0;
        for (const auto outcome : successor.outcomes())
        {
            EXPECT_FALSE(outcome.failed());
            if constexpr (tyr::ChanceEnvironment<E>)
                total += outcome.probability();
            else
                total += 1;
        }
        result.emplace_back(successor.outcomes().size(), total);
    }
    std::ranges::sort(result);
    return result;
}

/// A oneof gives an adversary several outcomes, without probabilities, alike ground and lifted.
TEST(TyrTests, NondeterministicSuccessorsHoldAnAdversarysOutcomes)
{
    const auto lifted = benchmark_task("nondeterministic", "ipc2008-faults");
    const auto counts = outcome_counts<tyr::NondeterministicTag, LiftedTag>(lifted);
    ASSERT_FALSE(counts.empty());
    EXPECT_GT(counts.back().first, 1);
    const auto execution_context = ygg::ExecutionContext::create(1);
    const auto ground = lifted->instantiate_ground_task(*execution_context).task;
    ASSERT_TRUE(ground);
    EXPECT_EQ((outcome_counts<tyr::NondeterministicTag, GroundTag>(ground)), counts);
}

/// A probabilistic effect gives chance several outcomes whose probabilities sum to 1, alike ground and lifted.
TEST(TyrTests, ProbabilisticSuccessorsHoldChancesOutcomes)
{
    const auto lifted = benchmark_task("probabilistic", "ippc2004-bw-nc-pc-nr");
    const auto counts = outcome_counts<tyr::ProbabilisticTag, LiftedTag>(lifted);
    ASSERT_FALSE(counts.empty());
    EXPECT_GT(counts.back().first, 1);
    for (const auto& [size, total] : counts)
        EXPECT_NEAR(total, 1.0, 1e-9);
    const auto execution_context = ygg::ExecutionContext::create(1);
    const auto ground = lifted->instantiate_ground_task(*execution_context).task;
    ASSERT_TRUE(ground);
    EXPECT_EQ((outcome_counts<tyr::ProbabilisticTag, GroundTag>(ground)).size(), counts.size());
}

/// An environment whose shape a task's choices do not have is not made: the deterministic one for a oneof, chance alone
/// for a oneof, an adversary alone for a probabilistic effect.
TEST(TyrTests, EnvironmentsRejectOutcomesTheyDoNotModel)
{
    auto oneof = Components<LiftedTag>(benchmark_task("nondeterministic", "ipc2008-faults"));
    EXPECT_THROW(static_cast<void>(oneof.environment<tyr::DeterministicTag>()), std::invalid_argument);
    EXPECT_THROW(static_cast<void>(oneof.environment<tyr::ProbabilisticTag>()), std::invalid_argument);

    auto probabilistic = Components<LiftedTag>(benchmark_task("probabilistic", "ippc2004-bw-nc-pc-nr"));
    EXPECT_THROW(static_cast<void>(probabilistic.environment<tyr::NondeterministicTag>()), std::invalid_argument);
}

}
}
