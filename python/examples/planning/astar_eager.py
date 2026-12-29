# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Off-the-shelf A* eager with customization points explained.

Example usage (benchmark files are provided by the pypddl-datasets package):

    GRIPPER=$(python3 -c "import pypddl_datasets; print(pypddl_datasets.fetch_domain('classical/tests/gripper').path)")
    python3 python/examples/planning/astar_eager.py -D "$GRIPPER/domain.pddl" -P "$GRIPPER/test-1.pddl"

Author: Dominik Drexler (dominik.drexler@liu.se)
"""

import argparse
from pathlib import Path

from typing_extensions import override

from pytyr.formalism import ConjunctiveConditionGround, Parser
from pytyr.planning import SearchStatus, StateDelta, Statistics

# Note: we can easily switch between lifted and ground planning by swapping the submodule,
# e.g., from pytyr.planning.ground import ..., and from pytyr.planning.ground.deterministic.astar_eager import ...
from pytyr.planning.lifted import (
    AxiomEvaluator,
    ConjunctiveGoalStrategy,
    ExtendedStateBuilderView,
    GoalCountHeuristic,
    GoalStrategy,
    Heuristic,
    PruningStrategy,
    StateRepository,
    SuccessorGenerator,
    Task,
    UnextendedNodeBuilderView,
    UnextendedStateBuilderView,
)
from pytyr.planning.lifted.deterministic import Environment, PlanBuilderView
from pytyr.planning.lifted.deterministic.astar_eager import (
    DefaultEventHandler,
    EventHandler,
    Options,
    find_solution,
)

# Lazy Greedy Best-First Search (GBFS) exposes an almost identical interface,
# although some options and EventHandler events differ slightly.
# To switch the search algorithm, typically only the import above needs to be changed:
# import Options, EventHandler, DefaultEventHandler, and find_solution
# from pytyr.planning.lifted.deterministic.gbfs_lazy instead.


class CustomHeuristic(Heuristic):
    """CustomHeuristic derives from Heuristic to implement custom heuristics."""

    @override
    def set_goal(self, goal: ConjunctiveConditionGround) -> None:
        pass

    @override
    def evaluate(self, state: ExtendedStateBuilderView) -> float:
        """Is called with states extended by the axioms: their derived atoms with them."""
        raise NotImplementedError


class CustomPruningStrategy(PruningStrategy):
    """CustomPruningStrategy derives from PruningStrategy to implement custom strategies to prune states in search.

    A prominent example is Iterative Width (IW) that prunes state in a breadth-first (BrFS) search
    based on a state novelty criteria.
    """

    @override
    def should_prune_state(self, state: UnextendedStateBuilderView) -> bool:
        """Is checked for the initial state."""
        raise NotImplementedError

    @override
    def should_prune_successor_state(
        self, succ_state: UnextendedStateBuilderView, delta: StateDelta, parent_is_start: bool, is_new: bool
    ) -> bool:
        """Is checked for every generated state."""
        raise NotImplementedError


class CustomGoalStrategy(GoalStrategy):
    """CustomGoalStrategy derives from GoalStrategy to implement custom strategies to terminate search at a goal state.

    A prominent example is Serialized Iterative Width (SIW) that repeatedly calls IW
    to greedily achieve one goal atom at a time.
    """

    @override
    def is_static_goal_satisfied(self, task: Task) -> bool:
        """Is checked before running a search."""
        raise NotImplementedError

    @override
    def is_dynamic_goal_satisfied(self, seed_state: ExtendedStateBuilderView, state: ExtendedStateBuilderView) -> bool:
        """Is checked for every generated state, extended by the axioms.

        For a goal without derived atoms, return False from reads_derived_atoms and implement
        is_unextended_goal_satisfied: it is checked instead, without evaluating the axioms.
        """
        raise NotImplementedError


class CustomEventHandler(EventHandler):
    """CustomEventHandler derives from EventHandler to react to search lifecycle events.

    Worker-local node events are intentionally C++-only. Common counters are returned
    with SearchResult instead of being maintained by an event handler.
    """

    @override
    def on_start_search(self, node: UnextendedNodeBuilderView, f_value: float) -> None:
        pass

    @override
    def on_end_search(self, status: SearchStatus, statistics: Statistics) -> None:
        pass

    @override
    def on_solved(self, plan: PlanBuilderView) -> None:
        pass


def main() -> None:
    """Run A* eager search with the goal count heuristic on the given task and print the plan."""
    arg_parser = argparse.ArgumentParser(description="A* Eager Search.")
    arg_parser.add_argument(
        "-D",
        "--domain-filepath",
        type=Path,
        required=True,
        help="The path to the PDDL domain file.",
    )
    arg_parser.add_argument(
        "-P",
        "--problem-filepath",
        type=Path,
        required=True,
        help="The path to the PDDL problem file.",
    )
    args = arg_parser.parse_args()

    domain_filepath: Path = args.domain_filepath
    problem_filepath: Path = args.problem_filepath

    parser = Parser(domain_filepath)
    lifted_task = Task(parser.parse_task(problem_filepath))
    heuristic = GoalCountHeuristic(lifted_task)
    axiom_evaluator = AxiomEvaluator(lifted_task)
    state_repository = StateRepository(lifted_task)
    successor_generator = SuccessorGenerator(lifted_task)

    # Every option has a default: Options() alone would do here.
    options = Options(
        event_handler=DefaultEventHandler(0),  # Prints search progress when verbosity is nonzero.
        goal_strategy=ConjunctiveGoalStrategy(axiom_evaluator),  # Ends in a state that satisfies the task's goal.
        pruning_strategy=PruningStrategy(),  # Never prunes
    )

    # The deterministic environment over the three services; Environment(lifted_task) makes services of its own.
    environment = Environment(successor_generator, state_repository, axiom_evaluator)
    search_result = find_solution(environment, heuristic, options)

    print("Search status:", search_result.status)
    print("Search statistics:", search_result.statistics)

    plan = search_result.plan

    if plan is not None:
        print(f"Found plan with length {len(plan)} and cost {plan.cost()}")
        print(plan)
    else:
        print("No solution was found.")


if __name__ == "__main__":
    main()
