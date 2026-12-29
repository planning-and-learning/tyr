# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Shared plumbing for heuristic fixture generators.

Typing note: the lifted and ground planning APIs are distinct nominal types, selected by a
runtime ``kind``. The selected module is therefore typed as a plain ``ModuleType`` (the one hop no
type checker can follow), while objects whose members we read back are ``cast`` to a small
Protocol so attribute/method access stays statically checked.
"""

from __future__ import annotations

import json
import math
import sys
from dataclasses import dataclass
from pathlib import Path
from types import ModuleType
from typing import Any, Literal, Protocol, TypeAlias, cast

import pypddl_datasets
from pypddl.formalism import ParserOptions

from pytyr.formalism import LiftedPlanningTask, Parser
from pytyr.planning import CostMode, ground as ground_planning, lifted as lifted_planning

ROOT = Path(__file__).resolve().parents[5]
BENCHMARKS_ROOT = pypddl_datasets.data_root()
BENCHMARKS_FIXTURE = ROOT / "tests/support/data/planning/benchmarks.json"

TaskKind: TypeAlias = Literal["lifted", "ground"]
HeuristicName: TypeAlias = Literal["rpg_max", "rpg_add", "rpg_ff", "lmcut"]
JsonNumber: TypeAlias = int | float
FixtureCase: TypeAlias = dict[str, object]

# Each configuration's cost mode (the RPG heuristics support unit cost only) and whether it uses positive normal form,
# which takes a ground task.
CONFIGURATIONS: dict[TaskKind, dict[str, tuple[CostMode, bool]]] = {
    "ground": {"unit": (CostMode.UNIT, False), "unit_positive_normal_form": (CostMode.UNIT, True)},
    "lifted": {"unit": (CostMode.UNIT, False)},
}


class _ParserLike(Protocol):
    # Precise view of the one overload we use; pytyr's stub types the path as an
    # unparametrized PathLike, which reads as partially-unknown under strict mode.
    def parse_task(self, task_filepath: str, parser_options: ParserOptions) -> LiftedPlanningTask: ...


class HeuristicLike(Protocol):
    def evaluate(self, state: object) -> float: ...


@dataclass(frozen=True)
class Context:
    kind: TaskKind
    # Opaque handles: only ever passed back into pytyr, never inspected here.
    task: Any
    state_repository: Any
    axiom_evaluator: Any
    successor_generator: Any


def as_json_number(value: float) -> JsonNumber:
    rounded = round(value)
    if math.isfinite(value) and abs(value - rounded) < 1e-9:
        return int(rounded)
    return value


def parse_task(domain_file: Path, task_file: Path) -> LiftedPlanningTask:
    parser_options = ParserOptions()
    parser_options.add_action_costs = True
    parser = cast("_ParserLike", Parser(str(domain_file), parser_options))
    return parser.parse_task(str(task_file), parser_options)


def make_context(kind: TaskKind, domain_file: Path, task_file: Path) -> Context:
    lifted_task = lifted_planning.Task(parse_task(domain_file, task_file))

    if kind == "lifted":
        axiom_evaluator = lifted_planning.AxiomEvaluator(lifted_task)
        state_repository = lifted_planning.StateRepository(lifted_task)
        successor_generator = lifted_planning.SuccessorGenerator(lifted_task)
        return Context(kind, lifted_task, state_repository, axiom_evaluator, successor_generator)

    options = lifted_planning.GroundTaskInstantiationOptions(disable_goal_relevance=True)
    instantiation = lifted_task.instantiate_ground_task(options)
    task = instantiation.task
    axiom_evaluator = ground_planning.AxiomEvaluator(task)
    state_repository = ground_planning.StateRepository(task)
    successor_generator = ground_planning.SuccessorGenerator(task)
    return Context(kind, task, state_repository, axiom_evaluator, successor_generator)


def planning_module(context: Context) -> ModuleType:
    """The runtime-selected planning module for this context's kind (see module docstring)."""
    return lifted_planning if context.kind == "lifted" else ground_planning


def make_heuristic(
    context: Context, heuristic_name: HeuristicName, cost_mode: CostMode, positive_normal_form: bool
) -> HeuristicLike:
    planning = planning_module(context)
    options = {"positive_normal_form": positive_normal_form}
    if heuristic_name == "rpg_max":
        return cast("HeuristicLike", planning.MaxRPGHeuristic(context.task, cost_mode, **options))
    if heuristic_name == "rpg_add":
        return cast("HeuristicLike", planning.AddRPGHeuristic(context.task, cost_mode, **options))
    if heuristic_name == "rpg_ff":
        return cast("HeuristicLike", planning.FFRPGHeuristic(context.task, cost_mode, **options))
    return cast("HeuristicLike", planning.LMCutHeuristic(context.task, cost_mode, **options))


def evaluate_initial(
    context: Context, heuristic_name: HeuristicName, cost_mode: CostMode, positive_normal_form: bool
) -> JsonNumber:
    node = context.state_repository.initial_node()
    state = context.axiom_evaluator.extend(node.state().unpack())
    heuristic = make_heuristic(context, heuristic_name, cost_mode, positive_normal_form)
    return as_json_number(float(heuristic.evaluate(state)))


def generate_case(kind: TaskKind, heuristic_name: HeuristicName, case: FixtureCase) -> FixtureCase:
    domain_file = BENCHMARKS_ROOT / str(case["domain_file"])
    task_file = BENCHMARKS_ROOT / str(case["task_file"])
    context = make_context(kind, domain_file, task_file)
    result: FixtureCase = {"name": case["name"], "domain_file": case["domain_file"], "task_file": case["task_file"]}
    configs: dict[str, object] = {}
    skipped: dict[str, str] = {}

    for key, (cost_mode, positive_normal_form) in CONFIGURATIONS[kind].items():
        try:
            configs[key] = {"h": evaluate_initial(context, heuristic_name, cost_mode, positive_normal_form)}
        except ValueError as error:
            skipped[key] = str(error)

    if configs:
        result["configs"] = configs
    if skipped:
        result["skipped"] = skipped
    return result


def generate_fixture(kind: TaskKind, fixture: Path, heuristic_name: HeuristicName, filters: set[str]) -> None:
    suite = cast("FixtureCase", json.loads(fixture.read_text()))
    benchmark_suite = cast("FixtureCase", json.loads(BENCHMARKS_FIXTURE.read_text()))
    cases_in = cast("list[FixtureCase]", benchmark_suite["cases"])
    cases: list[FixtureCase] = []
    for case in cases_in:
        if filters and case["name"] not in filters:
            continue
        print(f"Generating {kind}::{heuristic_name} :: {case['name']}", flush=True)
        cases.append(generate_case(kind, heuristic_name, case))

    out = fixture if not filters else fixture.with_name(f"{fixture.name}.generated")
    header = {key: value for key, value in suite.items() if key != "cases"}
    out.write_text(json.dumps({**header, "cases": cases}, indent=4) + "\n")
    print(f"Wrote {out}")


def generate_main(fixtures: dict[TaskKind, Path], heuristic_name: HeuristicName) -> None:
    filters = set(sys.argv[1:])
    for kind, fixture in fixtures.items():
        generate_fixture(kind, fixture, heuristic_name, filters)
