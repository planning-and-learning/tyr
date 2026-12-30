// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/parser.hpp"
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
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/successors/applicability.hpp"
#include "tyr/planning/successors/successor_generator.hpp"
#include "tyr/planning/successors/transition_view.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <urd/elements/clone.hpp>
#include <urd/elements/view.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/std_set.hpp>
#include <urd/store.hpp>
#include <utility>

namespace tyr::tests::planning_temporal_successors
{
namespace
{
constexpr const char* work_domain = "work/domain.pddl";  // under task_fixture

constexpr const char* work_problem = "work/work-1.pddl";  // under task_fixture

/// What a transition does, to compare transitions by: apply an instantaneous action, start a durative one, end an open
/// one, or apply the next timed initial literals.
enum class Step : std::uint8_t
{
    APPLY,
    START,
    END,
    TIMED_LITERAL,
};

/// A transition in a form to compare ground and lifted ones by: what it does, its action (name and objects), and the
/// position of the open action an end ends.
using Label = std::tuple<Step, std::string, std::uint32_t>;

/// A binding's action and objects (a row in any form: its relation in whichever form the row holds it, its objects
/// through the row's repository), and whether its action is durative.
template<typename Row>
std::pair<std::string, bool> name_of(const Row& row)
{
    auto name = std::string();
    const auto durative = formalism::is_durative(formalism::action_of(row));
    urd::visit_view(row.relation(),
                    [&](const auto& relation)
                    {
                        name = relation.name().str();
                        for (std::size_t column = 0; column < relation.arity(); ++column)
                            name += " " + urd::resolve(row.template get<urd::index<formalism::Object>>(column), row.context()).name().str();
                    });
    return { name, durative };
}

/// A transition (any reading: stored, built, or a label) in that form.
template<typename Reading>
Label label_of(const Reading& transition)
{
    return planning::visit_transition(transition,
                                      [&]<typename V>(const V& view) -> Label
                                      {
                                          using T = urd::view_kind_t<V>;
                                          EXPECT_EQ(transition.binding().has_value(), (requires { view.binding(); }));
                                          if constexpr (std::same_as<T, planning::ActionTransition>)
                                              return urd::visit_view(view.binding(),
                                                                     [](const auto& row) -> Label
                                                                     {
                                                                         const auto [name, durative] = name_of(row);
                                                                         return { durative ? Step::START : Step::APPLY, name, 0 };
                                                                     });
                                          else if constexpr (std::same_as<T, planning::EndTransition>)
                                              return urd::visit_view(view.binding(),
                                                                     [&](const auto& row) -> Label { return { Step::END, name_of(row).first, view.open() }; });
                                          else
                                              return { Step::TIMED_LITERAL, "", 0 };
                                      });
}

/// A node read through its repository.
template<TaskKind Kind>
planning::NodeBuilderView<Kind> view_of(const planning::NodeBuilder<Kind>& node, const planning::StateRepository<Kind>& repository)
{ return urd::resolve(node, repository); }

/// A task's services, and its deterministic and general environments over them.
template<TaskKind Kind>
struct Services
{
    planning::AxiomEvaluatorPtr<Kind> axiom_evaluator;
    planning::StateRepositoryPtr<Kind> repository;
    planning::SuccessorGeneratorPtr<Kind> generator;
    planning::Environment<tyr::DeterministicTag, Kind> deterministic;
    planning::Environment<tyr::GeneralTag, Kind> general;

    explicit Services(const planning::TaskPtr<Kind>& task) :
        axiom_evaluator(planning::AxiomEvaluator<Kind>::create(task)),
        repository(planning::StateRepository<Kind>::create(task)),
        generator(planning::SuccessorGenerator<Kind>::create(task)),
        deterministic(generator, repository, axiom_evaluator),
        general(generator, repository, axiom_evaluator)
    {
    }

    /// The task's initial node, its builder taken out.
    planning::NodeBuilder<Kind> initial_node() { return repository->initial_node(*axiom_evaluator).release(); }
};

/// Calls `reached` with the node of each outcome of `successor` (a general environment's successor of any kind) that did
/// not fail; a deterministic successor has one.
template<TaskKind Kind, typename S, typename Reached>
void for_each_reached(S& successor, Reached reached)
{
    if constexpr (std::same_as<S, planning::SuccessorBuilder<tyr::DeterministicTag, Kind>>)
    {
        reached(urd::built(successor.node));
    }
    else if constexpr (std::same_as<S, planning::SuccessorBuilder<tyr::GeneralTag, Kind>>)
    {
        for (auto& distribution : successor.distributions)
            for (auto& child : urd::built(distribution).outcomes)
                if (!urd::built(child).failed)
                    reached(urd::built(urd::built(child).node));
    }
    else
    {
        for (auto& child : successor.outcomes)
            if (!urd::built(child).failed)
                reached(urd::built(urd::built(child).node));
    }
}

/// Calls `callback` with each applicable successor of `node` in the general environment, its outcome states closed under
/// the axioms and registered (a node of one is moved out of it); false from `callback` stops.
template<TaskKind Kind, typename Callback>
void for_each_registered_successor(Services<Kind>& services, const planning::NodeBuilder<Kind>& node, Callback callback)
{
    services.general.for_each_successor(view_of(node, *services.repository),
                                        [&]<typename S>(S& successor)
                                        {
                                            // The axiom step: a transition whose outcomes all fail there is not applicable.
                                            services.repository->find(successor);
                                            services.axiom_evaluator->extend(successor, *services.repository);
                                            if (!services.generator->applicable(successor, *services.repository))
                                                return true;
                                            auto interned = services.repository->insert(successor).release();
                                            return callback(interned);
                                        });
}

/// The search space of a task explored breadth first through successors with outcomes: per depth the sorted labels of
/// the transitions generated, and the depth at which a goal state is first reached (each node once).
template<TaskKind Kind>
std::pair<urd::Sequence<urd::Sequence<Label>>, std::optional<std::size_t>> explore(const planning::TaskPtr<Kind>& task, std::size_t max_depth)
{
    auto services = Services<Kind>(task);
    auto& state_repository = services.repository;
    auto initial = services.initial_node();

    auto layers = urd::Sequence<urd::Sequence<Label>>();
    auto goal_depth = std::optional<std::size_t>();
    auto seen = urd::Set<urd::index<planning::State<Kind>>, urd::sorted> {};
    seen.insert(view_of(initial, *state_repository).state().index());
    auto layer = urd::Sequence<planning::NodeBuilder<Kind>>();
    layer.push_back(std::move(initial));
    const auto goal = task->task().goal();
    for (std::size_t depth = 0; depth < max_depth && !layer.empty(); ++depth)
    {
        auto labels = urd::Sequence<Label>();
        auto next = urd::Sequence<planning::NodeBuilder<Kind>>();
        for (const auto& node : layer)
            for_each_registered_successor(services,
                                          node,
                                          [&]<typename S>(S& successor)
                                          {
                                              labels.push_back(label_of(urd::resolve(std::as_const(successor), std::as_const(*state_repository)).label()));
                                              for_each_reached<Kind>(successor,
                                                                     [&](const planning::NodeBuilder<Kind>& reached)
                                                                     {
                                                                         if (seen.insert(view_of(reached, *state_repository).state().index()).second)
                                                                             next.push_back(urd::clone(reached));
                                                                     });
                                              return true;
                                          });
        std::ranges::sort(labels);
        layers.push_back(std::move(labels));
        for (const auto& node : next)
        {
            const auto view = view_of(node, *state_repository);
            const auto state = view.state().unpack();
            if (!goal_depth && planning::is_applicable(goal, planning::state_context_of(view, state)))
                goal_depth = depth + 1;
        }
        layer = std::move(next);
    }
    return { layers, goal_depth };
}

/// Both kinds of a task explored alike.
std::pair<urd::Sequence<urd::Sequence<Label>>, std::optional<std::size_t>> explore_both(formalism::PlanningTask<LiftedTag> formalism_task,
                                                                                        std::size_t max_depth)
{
    const auto lifted = planning::Task<LiftedTag>::create(std::move(formalism_task));
    const auto ground = lifted->instantiate_ground_task().task;
    EXPECT_TRUE(ground);
    const auto result = explore<LiftedTag>(lifted, max_depth);
    if (ground)
    {
        EXPECT_EQ(explore<GroundTag>(ground, max_depth), result);
    }
    return result;
}

using enum Step;

/// Snap transitions with over-all conditions: from the initial state each action can start; while work runs, block may not
/// start (it would falsify work's over-all condition); an open action can end; both works started and ended reach the
/// goal.
TEST(TyrTests, TemporalTransitionsStartEndAndProtectOverAll)
{
    auto parser = formalism::Parser(task_fixture(work_domain));
    const auto [layers, goal_depth] = explore_both(parser.parse_task(task_fixture(work_problem)), 5);

    ASSERT_GE(layers.size(), 2);
    EXPECT_EQ(layers[0], (urd::Sequence<Label> { { START, "block", 0 }, { START, "work o1", 0 }, { START, "work o2", 0 } }));
    // After work(o1) starts: work(o2) starts or work(o1) ends (block may not start); likewise after work(o2); after block
    // starts: it ends (a work started now would have its over-all condition false).
    EXPECT_EQ(layers[1],
              (urd::Sequence<Label> { { START, "work o1", 0 }, { START, "work o2", 0 }, { END, "block", 0 }, { END, "work o1", 0 }, { END, "work o2", 0 } }));
    EXPECT_EQ(goal_depth, std::optional<std::size_t>(4));
}

/// A temporal benchmark is explored alike ground and lifted (lifted without grounding any action).
TEST(TyrTests, TemporalTransitionsOfABenchmark)
{
    const auto domain = std::filesystem::path(BENCHMARKS_DIR) / "temporal" / "tests" / "ipc2002-depots-time-simple-automatic";
    auto parser = formalism::Parser(domain / "domain.pddl");
    const auto [layers, goal_depth] = explore_both(parser.parse_task(domain / "test-1.pddl"), 3);
    ASSERT_EQ(layers.size(), 3);
    EXPECT_FALSE(layers[0].empty());
    EXPECT_TRUE(std::ranges::any_of(layers[1], [](const Label& label) { return std::get<0>(label) == END; }));
}

/// Applies the first transition `matches(label)` accepts, its first outcome: the successor node.
template<TaskKind Kind, typename Matches>
std::optional<planning::NodeBuilder<Kind>> step(Services<Kind>& services, const planning::NodeBuilder<Kind>& node, Matches matches)
{
    auto result = std::optional<planning::NodeBuilder<Kind>>();
    for_each_registered_successor(services,
                                  node,
                                  [&]<typename S>(S& successor)
                                  {
                                      if (matches(label_of(urd::resolve(std::as_const(successor), std::as_const(*services.repository)).label())))
                                          for_each_reached<Kind>(successor,
                                                                 [&](const planning::NodeBuilder<Kind>& reached)
                                                                 {
                                                                     if (!result)
                                                                         result = urd::clone(reached);
                                                                 });
                                      return !result;
                                  });
    return result;
}

/// Under (minimize (total-time)), a node's metric is its makespan: both works start at 0 and end at 2.
template<TaskKind Kind>
void expect_makespan_metric(const planning::TaskPtr<Kind>& task)
{
    auto services = Services<Kind>(task);
    auto node = services.initial_node();
    for (const auto* name : { "work o1", "work o2" })
    {
        auto started = step(services, node, [&](const Label& label) { return std::get<0>(label) == START && std::get<1>(label) == name; });
        if (!started.has_value())
        {
            ADD_FAILURE() << name << " does not start";
            return;
        }
        EXPECT_DOUBLE_EQ(started->metric, 0);
        node = std::move(*started);
    }
    for (std::size_t i = 0; i < 2; ++i)
    {
        auto ended = step(services, node, [](const Label& label) { return std::get<0>(label) == END; });
        if (!ended.has_value())
        {
            ADD_FAILURE() << "no end";
            return;
        }
        EXPECT_DOUBLE_EQ(ended->metric, 2);
        node = std::move(*ended);
    }
}

TEST(TyrTests, TemporalTransitionsMeasureTheMakespan)
{
    const auto problem = task_fixture("work/work-2.pddl");
    auto parser = formalism::Parser(task_fixture(work_domain));
    const auto lifted = planning::Task<LiftedTag>::create(parser.parse_task(problem));
    expect_makespan_metric<LiftedTag>(lifted);
    const auto ground = lifted->instantiate_ground_task().task;
    ASSERT_TRUE(ground);
    expect_makespan_metric<GroundTag>(ground);
}

/// Applies the transitions `labels` accepts in turn, each its first outcome; the metrics of the nodes reached (fewer where
/// one fails).
template<TaskKind Kind>
urd::Sequence<double> run(const planning::TaskPtr<Kind>& task, const urd::Sequence<std::pair<Step, std::string>>& labels)
{
    auto services = Services<Kind>(task);
    auto nodes = urd::Sequence<planning::NodeBuilder<Kind>>();
    nodes.push_back(services.initial_node());
    for (const auto& [kind, name] : labels)
    {
        auto next = step(services, nodes.back(), [&](const Label& label) { return std::get<0>(label) == kind && std::get<1>(label) == name; });
        if (!next.has_value())
            break;
        nodes.push_back(std::move(*next));
    }
    auto metrics = urd::Sequence<double>();
    for (const auto& node : nodes)
        metrics.push_back(node.metric);
    return metrics;
}

/// The metrics of the nodes `run` reaches, ground and lifted (which must agree).
urd::Sequence<double>
run_both(const std::filesystem::path& domain, const std::filesystem::path& problem, const urd::Sequence<std::pair<Step, std::string>>& labels)
{
    auto parser = formalism::Parser(domain);
    const auto lifted = planning::Task<LiftedTag>::create(parser.parse_task(problem));
    const auto metrics = run<LiftedTag>(lifted, labels);
    const auto ground = lifted->instantiate_ground_task().task;
    EXPECT_TRUE(ground);
    if (ground)
    {
        EXPECT_EQ(run<GroundTag>(ground, labels), metrics);
    }
    return metrics;
}

/// A duration interval: the action may end as soon as its lower bound allows.
TEST(TyrTests, TemporalTransitionsBoundDurations)
{
    const auto domain = task_fixture("charge/domain.pddl");
    const auto problem = task_fixture("charge/charge-1.pddl");
    const auto metrics = run_both(domain, problem, { { START, "charge" }, { END, "charge" } });
    ASSERT_EQ(metrics.size(), 3);
    EXPECT_DOUBLE_EQ(metrics[2], 1);
}

/// A metric over total-cost and total-time: the start costs nothing at time 0, the end 5 at time 2, so 7.
TEST(TyrTests, TemporalTransitionsAccumulateTotalCostAndTotalTime)
{
    const auto domain = task_fixture("durations/domain_combined.pddl");
    const auto problem = task_fixture("durations/combined-1.pddl");
    const auto metrics = run_both(domain, problem, { { START, "go" }, { END, "go" } });
    EXPECT_EQ(metrics, (urd::Sequence<double> { 0, 0, 7 }));
}

/// A maximized metric: a node's metric is its value (3 after gaining), its direction maximize and its cost the metric
/// negated.
TEST(TyrTests, TransitionsExposeAMaximizedMetric)
{
    const auto domain = task_fixture("maximize/domain.pddl");
    const auto problem = task_fixture("maximize/maximize-1.pddl");
    auto parser = formalism::Parser(domain);
    const auto task = planning::Task<LiftedTag>::create(parser.parse_task(problem));
    auto services = Services<LiftedTag>(task);
    const auto initial = services.initial_node();
    auto reached = step(services, initial, [](const Label& label) { return std::get<1>(label) == "gain"; });
    ASSERT_TRUE(reached.has_value());
    const auto view = view_of(reached.value(), *services.repository);
    EXPECT_DOUBLE_EQ(view.metric(), 3);
    EXPECT_EQ(task->task().direction(), formalism::OptimizationDirection::Maximize);
    EXPECT_DOUBLE_EQ(view.cost(), -3);
}

constexpr const char* window_domain = "window/domain.pddl";  // under task_fixture

constexpr const char* window_problem = "window/window-1.pddl";  // under task_fixture

/// Timed initial literals open and close a window: an action that fits runs inside it (it starts after the opening, its
/// end before the closing); one that does not fit cannot have the closing after its end.
TEST(TyrTests, TemporalTransitionsFitTimedInitialLiterals)
{
    const auto fits =
        run_both(task_fixture(window_domain), task_fixture(window_problem), { { TIMED_LITERAL, "" }, { START, "go" }, { END, "go" }, { TIMED_LITERAL, "" } });
    ASSERT_EQ(fits.size(), 5);
    EXPECT_NEAR(fits[1], 5, 1e-9);
    EXPECT_NEAR(fits[3], 7, 1e-9);
    EXPECT_NEAR(fits[4], 10, 1e-9);

    // crawl ends at 11 at the earliest: its end cannot come later than the closing at 10, still pending.
    const auto overruns = run_both(task_fixture(window_domain),
                                   task_fixture(window_problem),
                                   { { TIMED_LITERAL, "" }, { START, "crawl" }, { END, "crawl" }, { TIMED_LITERAL, "" } });
    EXPECT_EQ(overruns.size(), 3);
}

/// A timed effect whose over-all part reads a derived atom applies at the end exactly where the atom holds in every state
/// from after the start up to the end: as one that reads the fact the atom is derived from.
TEST(TyrTests, TemporalTransitionsApplyTimedEffectsOfDerivedAtoms)
{
    const auto applies = [](const char* problem, urd::Sequence<std::pair<Step, std::string>> labels)
    {
        const auto seen = [&](const char* action)
        {
            auto probed = labels;
            probed.emplace_back(APPLY, action);
            const auto reached = run_both(task_fixture("timed-derived/domain.pddl"), task_fixture(problem), probed).size();
            EXPECT_GE(reached, labels.size() + 1) << "the transitions before " << action << " do not apply";
            return reached == probed.size() + 1;
        };
        const auto derived = seen("see-derived");
        EXPECT_EQ(derived, seen("see-plain"));
        return derived;
    };
    const auto* steady = "timed-derived/timed-derived-1.pddl";
    EXPECT_TRUE(applies(steady, { { START, "run" }, { END, "run" } }));
    // It fails in the state the end leaves, in one before it, and only before the start.
    EXPECT_FALSE(applies(steady, { { START, "run" }, { APPLY, "cut" }, { END, "run" } }));
    EXPECT_FALSE(applies(steady, { { START, "run" }, { APPLY, "cut" }, { APPLY, "restore" }, { END, "run" } }));
    EXPECT_TRUE(applies(steady, { { APPLY, "cut" }, { START, "boot" }, { END, "boot" } }));
    // In the state the next timed initial literal leaves.
    EXPECT_FALSE(applies("timed-derived/timed-derived-2.pddl", { { START, "run" }, { TIMED_LITERAL, "" }, { TIMED_LITERAL, "" }, { END, "run" } }));
}

/// Required concurrency: cooking needs light over all, which only a burning match gives; the plan nests cooking inside the
/// match, and the same action may also run twice at once.
TEST(TyrTests, TemporalTransitionsAllowRequiredConcurrencyAndSelfOverlap)
{
    const auto domain = task_fixture("kitchen/domain.pddl");
    const auto problem = task_fixture("kitchen/kitchen-1.pddl");
    const auto nested = run_both(domain, problem, { { START, "light-match" }, { START, "cook" }, { END, "cook" }, { END, "light-match" } });
    ASSERT_EQ(nested.size(), 5);
    EXPECT_NEAR(nested[3], 2, 1e-9);
    EXPECT_NEAR(nested[4], 5, 1e-9);
    // Two cooks at once inside the match.
    const auto overlapping = run_both(domain, problem, { { START, "light-match" }, { START, "cook" }, { START, "cook" }, { END, "cook" }, { END, "cook" } });
    EXPECT_EQ(overlapping.size(), 6);
}

/// A transition and the node it reaches, to compare the deterministic environment's successors with the general one's
/// single outcomes by: what it does, its action (name and objects), the open action it ends, and the reached state's index
/// and metric.
using Reached = std::tuple<Step, std::string, std::uint32_t, std::uint32_t, ygg::float_t>;

/// The deterministic successors of `node` that can happen (the four steps: find, extend, applicable, insert), and the
/// labels of those that cannot (an open over-all condition fails).
template<TaskKind Kind>
std::pair<urd::Sequence<Reached>, urd::Sequence<Label>> deterministic_successors(Services<Kind>& services, const planning::NodeBuilder<Kind>& node)
{
    auto reached = urd::Sequence<Reached>();
    auto failed = urd::Sequence<Label>();
    services.deterministic.for_each_successor(view_of(node, *services.repository),
                                              [&](planning::SuccessorBuilder<tyr::DeterministicTag, Kind>& successor)
                                              {
                                                  const auto label =
                                                      label_of(planning::TransitionLabel<Kind>(&urd::built(successor.label), services.repository.get()));
                                                  services.repository->find(successor);
                                                  services.axiom_evaluator->extend(successor, *services.repository);
                                                  if (!services.generator->applicable(successor, *services.repository))
                                                  {
                                                      failed.push_back(label);
                                                      return;
                                                  }
                                                  const auto labeled = services.repository->insert(successor).release();
                                                  const auto& reached_node = urd::built(labeled.node);
                                                  const auto& [kind, name, open] = label;
                                                  reached.emplace_back(kind, name, open, urd::built(reached_node.state).index.value, reached_node.metric);
                                              });
    std::ranges::sort(reached);
    std::ranges::sort(failed);
    return { reached, failed };
}

/// The general environment's successors of `node` (each deterministic in a task without oneof and probabilistic
/// effects), in the same form.
template<TaskKind Kind>
urd::Sequence<Reached> general_successors(Services<Kind>& services, const planning::NodeBuilder<Kind>& node)
{
    auto reached = urd::Sequence<Reached>();
    for_each_registered_successor(services,
                                  node,
                                  [&]<typename S>(S& successor)
                                  {
                                      if constexpr (std::same_as<S, planning::SuccessorBuilder<tyr::DeterministicTag, Kind>>)
                                      {
                                          const auto [kind, name, open] =
                                              label_of(urd::resolve(std::as_const(successor), std::as_const(*services.repository)).label());
                                          const auto& outcome = urd::built(successor.node);
                                          reached.emplace_back(kind, name, open, urd::built(outcome.state).index.value, outcome.metric);
                                      }
                                      else
                                      {
                                          ADD_FAILURE() << "a successor that is not deterministic";
                                      }
                                      return true;
                                  });
    std::ranges::sort(reached);
    return reached;
}

/// In a temporal task without oneof and probabilistic effects, the deterministic environment's successors are the
/// general environment's single outcomes, node by node along a breadth-first exploration; and starting block while work
/// runs is generated but not applicable (work's over-all condition fails on the closed state).
template<TaskKind Kind>
void expect_deterministic_temporal_successors(const planning::TaskPtr<Kind>& task)
{
    auto services = Services<Kind>(task);
    auto layer = urd::Sequence<planning::NodeBuilder<Kind>>();
    layer.push_back(services.initial_node());
    auto seen = urd::Set<std::uint32_t, urd::sorted> {};
    auto any_failed = false;
    for (std::size_t depth = 0; depth < 4 && !layer.empty(); ++depth)
    {
        auto next = urd::Sequence<planning::NodeBuilder<Kind>>();
        for (const auto& node : layer)
        {
            const auto [deterministic, failed] = deterministic_successors(services, node);
            EXPECT_EQ(deterministic, general_successors(services, node));
            any_failed =
                any_failed || std::ranges::any_of(failed, [](const Label& label) { return std::get<0>(label) == START && std::get<1>(label) == "block"; });
            for (const auto& [kind, name, open, state, metric] : deterministic)
                if (seen.insert(state).second)
                {
                    next.push_back(planning::keyed_node<Kind>(urd::index<planning::State<Kind>> { state }, metric));
                }
        }
        layer = std::move(next);
    }
    EXPECT_TRUE(any_failed);
}
}  // namespace

TEST(TyrTests, TemporalTransitionsDeterministicEqualGeneralSingleOutcomes)
{
    auto parser = formalism::Parser(task_fixture(work_domain));
    const auto lifted = planning::Task<LiftedTag>::create(parser.parse_task(task_fixture(work_problem)));
    expect_deterministic_temporal_successors<LiftedTag>(lifted);
    const auto ground = lifted->instantiate_ground_task().task;
    ASSERT_TRUE(ground);
    expect_deterministic_temporal_successors<GroundTag>(ground);
}

}  // namespace tyr::tests::planning_temporal_successors
