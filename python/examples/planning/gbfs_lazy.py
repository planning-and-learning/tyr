# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Custom lazy Greedy Best-First Search (GBFS) with customization points explained.

Tyr also provides an off-the-shelf implementation, which is almost identical
to the astar_eager.py example. Please familiarize yourself with astar_eager.py
before exploring this example.

Example usage (benchmark files are provided by the pypddl-datasets package):

    GRIPPER=$(python3 -c "import pypddl_datasets; print(pypddl_datasets.fetch_domain('classical/tests/gripper').path)")
    python3 python/examples/planning/gbfs_lazy.py -d "$GRIPPER/domain.pddl" -p "$GRIPPER/test-1.pddl"

Author: Dominik Drexler (dominik.drexler@liu.se)
"""

import argparse
from dataclasses import dataclass
from enum import Enum
from pathlib import Path
from queue import PriorityQueue

from pypddl.formalism import ParserOptions
from pyyggdrasil.execution import ExecutionContext

from pytyr.formalism import Parser
from pytyr.planning import SearchStatus
from pytyr.planning.lifted import (
    ActionTransitionBuilderView,
    AxiomEvaluator,
    ConjunctiveGoalStrategy,
    FFRPGHeuristic,
    Heuristic,
    NodeBuilder,
    NodeBuilderView,
    StateIndex,
    StateRepository,
    SuccessorGenerator,
    Task,
)
from pytyr.planning.lifted.deterministic import (
    Environment,
    PlanBuilder,
    PlanBuilderView,
    SuccessorBuilderView,
)

# A node: a builder's view (a successor's, one returned on its own, or one kept by its state's index).
AnyNode = NodeBuilderView


class SearchNodeStatus(Enum):
    """The lifecycle status of a search node."""

    NEW = 0
    OPEN = 1
    CLOSED = 2
    DEADEND = 3
    GOAL = 4


def kept(node: AnyNode) -> NodeBuilder:
    """The node `node` kept by its state's index: its g-value and accumulators with it."""
    accumulators = node.accumulators()
    return NodeBuilder(
        state=node.state().unpack().pack().index(),
        metric=node.metric(),
        total_cost=accumulators.total_cost,
        total_time=accumulators.total_time,
    )


def action_of(successor: SuccessorBuilderView) -> ActionTransitionBuilderView:
    """The action transition `successor` is by: a classical search expands actions only, any other is an error."""
    transition = successor.label().variant()
    if not isinstance(transition, ActionTransitionBuilderView):
        msg = f"gbfs_lazy expands actions only, not {type(transition).__name__}"
        raise TypeError(msg)
    return transition


def labeled_successor_nodes(environment: Environment, node: AnyNode) -> list[SuccessorBuilderView]:
    """The successors of `node`, each registered and labeled by its transition (stored).

    The search is deterministic: one successor state per transition (the deterministic environment), its state closed
    under the axioms, registered, and its label interned.
    """
    return list(environment.successors(node))


@dataclass
class SearchNode:
    """The search information of a state: its g-value, the parent state on the best known path, and its status."""

    g_value: float
    parent: StateIndex | None
    status: SearchNodeStatus


def backtrack_plan(
    goal_node: AnyNode,
    search_nodes: dict[StateIndex, SearchNode],
    environment: Environment,
) -> PlanBuilderView:
    """Backtracks from the goal search node to compute the labeled state trajectory."""
    state_repository = environment.state_repository()
    cur_state_index = goal_node.state().unpack().pack().index()
    backward_state_trajectory: list[StateIndex] = []

    while cur_state_index is not None:
        backward_state_trajectory.append(cur_state_index)
        search_node = search_nodes[cur_state_index]
        cur_state_index = search_node.parent

    # The trajectory contains at least the goal state.
    forward_state_trajectory = list(reversed(backward_state_trajectory))

    start = NodeBuilder(
        state=forward_state_trajectory[0],
        metric=search_nodes[forward_state_trajectory[0]].g_value,
        total_cost=0.0,
        total_time=0.0,
    )
    current_node: AnyNode = start.view(state_repository)
    successors: list[SuccessorBuilderView] = []

    for i in range(len(forward_state_trajectory) - 1):
        for successor in labeled_successor_nodes(environment, current_node):
            succ_node = successor.node()
            succ_state = succ_node.state().unpack()
            succ_state_index = succ_state.pack().index()

            if succ_state_index == forward_state_trajectory[i + 1]:
                successors.append(successor)
                current_node = successor.node()
                break

    return PlanBuilder(start_node=start, successors=successors).view(state_repository)


@dataclass
class SearchResult:
    """The outcome of the search: its status and, if solved, the plan."""

    status: SearchStatus
    plan: PlanBuilderView | None = None


def find_solution(task: Task, environment: Environment, heuristic: Heuristic) -> SearchResult:
    """Run lazy GBFS from the initial state until a state satisfies the task's goal."""
    state_repository = environment.state_repository()
    goal_strategy = ConjunctiveGoalStrategy(environment.axiom_evaluator())

    if not goal_strategy.is_static_goal_satisfied(task):
        return SearchResult(SearchStatus.UNSOLVABLE)

    root = state_repository.initial_node(environment.axiom_evaluator())
    initial_state = root.state().unpack()

    if goal_strategy.is_dynamic_goal_satisfied(initial_state, initial_state):
        return SearchResult(SearchStatus.SOLVED, PlanBuilder(start_node=root, successors=[]).view(state_repository))

    initial_h_value = heuristic.evaluate(initial_state)
    initial_g_value = root.metric()
    initial_state_index = initial_state.pack().index()

    search_nodes: dict[StateIndex, SearchNode] = {}
    search_nodes[initial_state_index] = SearchNode(initial_g_value, None, SearchNodeStatus.NEW)

    # The queue holds nodes kept by their states' indices (and their g-values), cheap to keep: such a node is read in
    # place through its state repository (packed.view(state_repository)), its state unpacked from the repository on
    # demand.
    # The step breaks ties in insertion order.
    queue: PriorityQueue[tuple[float, float, int, NodeBuilder]] = PriorityQueue()
    step = 0
    queue.put((initial_h_value, initial_g_value, step, kept(root)))

    while not queue.empty():
        _, _, _, packed = queue.get()
        current_node = packed.view(state_repository)
        state = current_node.state().unpack()
        state_index = state.pack().index()
        search_node = search_nodes[state_index]

        state_h_value = heuristic.evaluate(state)
        relaxed_plan = heuristic.relaxed_plan()

        search_node.status = SearchNodeStatus.CLOSED

        if state_h_value == float("inf"):
            search_node.status = SearchNodeStatus.DEADEND
            continue

        for successor in labeled_successor_nodes(environment, current_node):
            succ_node = successor.node()
            succ_state = succ_node.state().unpack()
            succ_g_value = succ_node.metric()
            succ_state_index = succ_state.pack().index()

            if succ_state_index not in search_nodes:
                search_nodes[succ_state_index] = SearchNode(succ_g_value, state_index, SearchNodeStatus.NEW)

            succ_search_node = search_nodes[succ_state_index]

            if succ_search_node.status != SearchNodeStatus.NEW:
                continue

            succ_search_node.parent = state_index

            if relaxed_plan is not None and action_of(successor).binding() in relaxed_plan:
                pass  # the action is applicable and in the relaxed plan: a preferred successor

            if goal_strategy.is_dynamic_goal_satisfied(initial_state, succ_state):
                return SearchResult(SearchStatus.SOLVED, backtrack_plan(succ_node, search_nodes, environment))

            succ_search_node.status = SearchNodeStatus.OPEN
            step += 1
            accumulators = succ_node.accumulators()
            succ_packed = NodeBuilder(
                state=succ_state_index,
                metric=succ_g_value,
                total_cost=accumulators.total_cost,
                total_time=accumulators.total_time,
            )
            queue.put((state_h_value, succ_g_value, step, succ_packed))

    return SearchResult(SearchStatus.EXHAUSTED)


def main() -> None:
    """Run the custom lazy GBFS with the FF heuristic on the given task and print the plan."""
    arg_parser = argparse.ArgumentParser(description="GBFS Lazy Search.")
    arg_parser.add_argument(
        "-d",
        "--domain-filepath",
        type=Path,
        required=True,
        help="Path to a PDDL domain file.",
    )
    arg_parser.add_argument(
        "-p",
        "--task-filepath",
        type=Path,
        required=True,
        help="Path to PDDL task file.",
    )
    args = arg_parser.parse_args()

    domain_filepath: Path = args.domain_filepath
    task_filepath: Path = args.task_filepath

    execution_context = ExecutionContext(2)
    parser_options = ParserOptions()
    parser = Parser(str(domain_filepath), parser_options)
    lifted_task = Task(parser.parse_task(str(task_filepath), parser_options))
    heuristic = FFRPGHeuristic(lifted_task, execution_context)
    axiom_evaluator = AxiomEvaluator(lifted_task, execution_context)
    state_repository = StateRepository(lifted_task)
    successor_generator = SuccessorGenerator(lifted_task, execution_context)

    environment = Environment(successor_generator, state_repository, axiom_evaluator)
    search_result = find_solution(lifted_task, environment, heuristic)

    print("Search status:", search_result.status)

    plan = search_result.plan

    if plan is not None:
        print(f"Found plan with length {plan.length()} and cost {plan.cost()}")
        print(plan)
    else:
        print("No solution was found.")


if __name__ == "__main__":
    main()
