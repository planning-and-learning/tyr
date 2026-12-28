# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Shared plumbing for the per-algorithm search-statistics fixture generators.

Each ``generate_<algorithm>.py`` script defines its fixture path, configuration list, and
a ``run_config`` callable producing the per-configuration JSON object for a :class:`ConfigRun`, then delegates to
:func:`generate_main`. Every configuration runs in a worker subprocess with an external
timeout; configurations that time out or fail are omitted from the fixture and skipped by
the tests. The recorded statistics pin the exact search trajectory, so the fixtures are
cross-platform determinism regression tests.

Filtered runs (case names as CLI arguments) write ``<fixture>.generated`` next to the
fixture instead of replacing it.

Typing note: the lifted and ground planning APIs are distinct nominal types, selected by a
runtime ``kind``. The selected module is therefore typed as a plain ``ModuleType`` (the one hop no
type checker can follow), while every object whose members we read back is ``cast`` to a small
Protocol so attribute/method access stays statically checked.
"""

from __future__ import annotations

import json
import math
import subprocess
import sys
from collections.abc import Callable, Mapping, Sequence
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
from datetime import timedelta
from pathlib import Path
from types import ModuleType
from typing import Any, Literal, Protocol, TypeAlias, TypedDict, cast

import pypddl_datasets
from pypddl.formalism import ParserOptions

from pytyr.formalism import LiftedPlanningTask, Parser
from pytyr.planning import (
    CostMode,
    SearchBudget,
    SearchStatus,
    Statistics,
    ground as ground_planning,
    lifted as lifted_planning,
)


class _ParserLike(Protocol):
    # Precise view of the one overload we use; pytyr's stub types the path as an
    # unparametrized PathLike, which reads as partially-unknown under strict mode.
    def parse_task(self, task_filepath: str, parser_options: ParserOptions) -> LiftedPlanningTask: ...


ROOT = Path(__file__).resolve().parents[5]
BENCHMARKS_ROOT = pypddl_datasets.data_root()
BENCHMARKS_FIXTURE = ROOT / "tests/support/data/planning/benchmarks.json"
MAX_NUM_STATES = 1_000_000
# Keep CI cheap: only configurations whose search finishes within MAX_TIME seconds are recorded;
# slower ones end OUT_OF_TIME and are flagged under the case-level "skipped" key so the gtest
# suites (and thus the GitHub action) never run them. The worker timeout additionally bounds
# parsing/grounding time.
MAX_TIME = 1.0
WORKER_TIMEOUT_SECONDS = 10
# Worker subprocesses are independent and single-threaded (), so running
# several concurrently only cuts regeneration wall time; recorded values are unaffected.
PARALLEL_WORKERS = 6

TaskKind: TypeAlias = Literal["lifted", "ground"]
Algorithm: TypeAlias = Literal["brfs", "astar_eager", "gbfs_lazy"]
HeuristicName: TypeAlias = Literal["blind", "hmax", "hadd", "hff", "hlmcut", "hlmcount"]
CostSuffix: TypeAlias = Literal["unit", "general"]
# A configuration: its heuristic and cost mode, and its number of search workers (threads).
ConfigSpec: TypeAlias = tuple[HeuristicName | None, CostSuffix | None, int]
JsonNumber: TypeAlias = int | float
FixtureCase: TypeAlias = dict[str, object]
ConfigResult: TypeAlias = dict[str, object]

HEURISTICS: tuple[HeuristicName, ...] = ("blind", "hmax", "hadd", "hff", "hlmcut")
COST_SUFFIXES: tuple[CostSuffix, ...] = ("unit", "general")
# The RPG heuristics support unit cost only; blind search also runs with the general metric.
SEQUENTIAL_SEARCH_CONFIGS: list[ConfigSpec] = [
    (heuristic, suffix, 1)
    for heuristic in HEURISTICS
    for suffix in COST_SUFFIXES
    if heuristic == "blind" or suffix == "unit"
]
# A parallel search's trajectory, and so its counters and plan, varies from run to run: its configuration records only
# what does not (see run_search_config).
PARALLEL_SEARCH_WORKERS = 4
# A* with these heuristics finds an optimal plan, whatever the workers' order.
ADMISSIBLE_HEURISTICS: tuple[HeuristicName, ...] = ("blind", "hmax", "hlmcut")


def with_parallel(configs: list[ConfigSpec]) -> list[ConfigSpec]:
    """`configs`, each also with PARALLEL_SEARCH_WORKERS workers."""
    return configs + [(heuristic, suffix, PARALLEL_SEARCH_WORKERS) for heuristic, suffix, _ in configs]


SEARCH_CONFIGS = with_parallel(SEQUENTIAL_SEARCH_CONFIGS)
# The landmark count depends on the path: sequential searches only.
LANDMARK_COUNT_CONFIG: ConfigSpec = ("hlmcount", "unit", 1)
RECORDED_STATUSES = (SearchStatus.SOLVED, SearchStatus.EXHAUSTED, SearchStatus.UNSOLVABLE)

SEARCH_STATUS_NAMES = {
    SearchStatus.SOLVED: "SOLVED",
    SearchStatus.EXHAUSTED: "EXHAUSTED",
    SearchStatus.UNSOLVABLE: "UNSOLVABLE",
    SearchStatus.CYCLE: "CYCLE",
    SearchStatus.FAILED: "FAILED",
    SearchStatus.IN_PROGRESS: "IN_PROGRESS",
    SearchStatus.OUT_OF_TIME: "OUT_OF_TIME",
    SearchStatus.OUT_OF_STATES: "OUT_OF_STATES",
}


class ConfigStatistics(TypedDict):
    num_generated_successors: int
    num_expanded: int
    num_deadends: int
    num_pruned: int


class PlanStatistics(TypedDict):
    cost: JsonNumber
    length: int
    actions: list[str]


# --- Protocols for the object surface the generators read back (see module docstring). ---


class PlanLike(Protocol):
    def __len__(self) -> int: ...
    def cost(self) -> float: ...


class SearchResultLike(Protocol):
    @property
    def status(self) -> SearchStatus: ...
    @property
    def plan(self) -> PlanLike | None: ...
    @property
    def statistics(self) -> Statistics: ...


class SearchOptionsLike(Protocol):
    search_budget: SearchBudget
    cost_mode: CostMode
    num_shared_search_workers: int


class AStarOptionsLike(SearchOptionsLike, Protocol):
    weight: float


@dataclass(frozen=True)
class ConfigRun:
    """One configuration of one fixture case: the task, the search configuration, and the suite it belongs to."""

    kind: TaskKind
    heuristic_name: HeuristicName | None
    cost_suffix: CostSuffix | None
    num_workers: int
    domain_file: Path
    task_file: Path
    suite: FixtureCase
    # Generation bounds every run by MAX_NUM_STATES and MAX_TIME; replaying a recorded fixture does not.
    apply_limits: bool


RunConfig: TypeAlias = Callable[[ConfigRun], "ConfigResult | str"]
"""A run_config returns the per-configuration fixture object, or a skip reason string."""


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


def planning_module(context: Context) -> ModuleType:
    """The runtime-selected planning module for this context's kind (see module docstring)."""
    return lifted_planning if context.kind == "lifted" else ground_planning


def algorithm_module(context: Context, name: str) -> ModuleType:
    """The runtime-selected bindings of algorithm `name` for this context's kind (see module docstring)."""
    return getattr(planning_module(context).deterministic, name)


def environment_of(
    context: Context,
) -> ground_planning.deterministic.Environment | lifted_planning.deterministic.Environment:
    """The deterministic environment over the context's services, as the searches take it."""
    return planning_module(context).deterministic.Environment(
        context.successor_generator, context.state_repository, context.axiom_evaluator
    )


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


def cost_mode_of(suffix: CostSuffix | None) -> CostMode:
    return CostMode.UNIT if suffix == "unit" else CostMode.GENERAL


def make_heuristic(context: Context, name: HeuristicName, cost_suffix: CostSuffix | None) -> object:
    planning = planning_module(context)
    if name == "blind":
        return planning.BlindHeuristic()
    if name == "hmax":
        return planning.MaxRPGHeuristic(context.task, cost_mode_of(cost_suffix))
    if name == "hadd":
        return planning.AddRPGHeuristic(context.task, cost_mode_of(cost_suffix))
    if name == "hff":
        return planning.FFRPGHeuristic(context.task, cost_mode_of(cost_suffix))
    if name == "hlmcount":
        return planning.LandmarkCountHeuristic(context.task)
    return planning.LMCutHeuristic(context.task, cost_mode_of(cost_suffix))


def counters_of(statistics: Statistics) -> ConfigStatistics:
    return ConfigStatistics(
        num_generated_successors=statistics.num_generated_successors(),
        num_expanded=statistics.num_expanded(),
        num_deadends=statistics.num_deadends(),
        num_pruned=statistics.num_pruned(),
    )


def plan_of(plan: PlanLike) -> PlanStatistics:
    return PlanStatistics(
        cost=as_json_number(float(plan.cost())),
        length=len(plan),
        actions=[line for line in str(plan).splitlines() if line],
    )


def config_label(heuristic_name: HeuristicName | None, cost_suffix: CostSuffix | None, num_workers: int) -> str:
    label = "default" if heuristic_name is None else f"{heuristic_name}_{cost_suffix}"
    return label if num_workers == 1 else f"{label}_parallel"


def run_search_config(algorithm: Algorithm, run: ConfigRun) -> ConfigResult | str:
    """Run one plain-search configuration and return its fixture object (counters + plan)."""
    context = make_context(run.kind, run.domain_file, run.task_file)
    module = algorithm_module(context, algorithm)
    options = cast("SearchOptionsLike", module.Options())
    options.num_shared_search_workers = run.num_workers
    if run.apply_limits:
        options.search_budget = SearchBudget(MAX_NUM_STATES, timedelta(seconds=MAX_TIME))

    if run.heuristic_name is None:
        result = cast(
            "SearchResultLike",
            module.find_solution(environment_of(context), options),
        )
    else:
        options.cost_mode = cost_mode_of(run.cost_suffix)
        if "weight" in run.suite:
            cast("AStarOptionsLike", options).weight = cast("float", run.suite["weight"])
        try:
            heuristic = make_heuristic(context, run.heuristic_name, run.cost_suffix)
        except ValueError as error:
            return f"unsupported heuristic: {error}"
        result = cast(
            "SearchResultLike",
            module.find_solution(environment_of(context), heuristic, options),
        )

    if result.status not in RECORDED_STATUSES:
        return f"status {SEARCH_STATUS_NAMES[result.status]} within {MAX_TIME}s/{MAX_NUM_STATES} states"

    plan = result.plan
    if run.num_workers > 1:
        # The search is complete, so its status holds; A* with an admissible heuristic finds an optimal plan (a shortest
        # one under unit cost), breadth-first search a shortest one.
        config: ConfigResult = {"status": SEARCH_STATUS_NAMES[result.status]}
        if plan is not None and algorithm == "astar_eager" and run.heuristic_name in ADMISSIBLE_HEURISTICS:
            if run.cost_suffix == "unit":
                config["plan_length"] = len(plan)
            else:
                config["plan_cost"] = as_json_number(float(plan.cost()))
        if plan is not None and algorithm == "brfs":
            config["plan_length"] = len(plan)
        return config

    config = dict(counters_of(result.statistics))
    if plan is not None:
        config["plan"] = plan_of(plan)
    return config


def run_config_external(module: str, fixture: Path, case_name: str, run: ConfigRun) -> ConfigResult | str:
    """Run one configuration in a worker subprocess of the generator ``module``; a timeout is a skip reason."""
    kind = run.kind
    label = config_label(run.heuristic_name, run.cost_suffix, run.num_workers)
    print(f"  running {kind}::{case_name} :: {label}", flush=True)
    command = [
        sys.executable,
        "-m",
        module,
        "--worker",
        str(fixture),
        kind,
        run.heuristic_name or "-",
        run.cost_suffix or "-",
        str(run.num_workers),
        str(run.domain_file),
        str(run.task_file),
    ]
    try:
        result = subprocess.run(command, capture_output=True, text=True, timeout=WORKER_TIMEOUT_SECONDS, check=False)
    except subprocess.TimeoutExpired:
        return f"worker timeout after {WORKER_TIMEOUT_SECONDS}s"

    if result.returncode != 0:
        detail = f": {result.stderr.strip()}" if result.stderr else ""
        msg = f"{kind}::{case_name} :: {label}: worker failed with code {result.returncode}{detail}"
        raise RuntimeError(msg)

    try:
        payload = cast("dict[str, object]", json.loads(result.stdout.splitlines()[-1]))
    except (IndexError, json.JSONDecodeError) as error:
        msg = f"{kind}::{case_name} :: {label}: invalid worker output: {error}"
        raise RuntimeError(msg) from error
    config = payload.get("config")
    if config is None:
        return str(payload.get("reason", "unknown"))
    return cast("ConfigResult", config)


def run_worker(run_config: RunConfig, argv: list[str]) -> None:
    _, fixture, kind, heuristic_name, cost_suffix, num_workers, domain_file, task_file = argv
    if kind not in ("lifted", "ground"):
        msg = f"unknown task kind: {kind}"
        raise ValueError(msg)
    heuristic = None if heuristic_name == "-" else cast("HeuristicName", heuristic_name)
    suffix = None if cost_suffix == "-" else cast("CostSuffix", cost_suffix)
    suite = cast("FixtureCase", json.loads(Path(fixture).read_text()))
    run = ConfigRun(
        kind, heuristic, suffix, int(num_workers), Path(domain_file), Path(task_file), suite, apply_limits=True
    )
    try:
        config = run_config(run)
    except ValueError as error:
        # The search does not take the task (IW and SIW reject a temporal one): a skip reason, as an unsupported
        # heuristic.
        config = f"rejected: {error}"
    print(json.dumps({"config": None, "reason": config} if isinstance(config, str) else {"config": config}))


def assemble_case(
    case: FixtureCase, configs: Sequence[ConfigSpec], results: dict[str, ConfigResult | str]
) -> FixtureCase:
    result: FixtureCase = {
        "name": case["name"],
        "domain_file": case["domain_file"],
        "task_file": case["task_file"],
    }

    skipped: dict[str, str] = {}
    for heuristic_name, cost_suffix, num_workers in configs:
        label = config_label(heuristic_name, cost_suffix, num_workers)
        config = results[label]
        # Where the sequential search runs out of time, a parallel one that does not was lucky.
        sequential = config_label(heuristic_name, cost_suffix, 1)
        if sequential in skipped and not isinstance(config, str):
            config = f"sequential: {skipped[sequential]}"
        if isinstance(config, str):
            print(f"Skipping {case['name']} :: {label}: {config}", flush=True)
            skipped[label] = config
        else:
            result[label] = config
    if skipped:
        result["skipped"] = skipped

    return result


def generate_main(
    script: Path, fixtures: Mapping[TaskKind, Path], configs: Sequence[ConfigSpec], run_config: RunConfig
) -> None:
    """Entry point for a generator script: handles --worker re-entry and case-name filters."""
    if len(sys.argv) > 1 and sys.argv[1] == "--worker":
        run_worker(run_config, sys.argv[1:])
        return

    filters = set(sys.argv[1:])
    benchmark_suite = cast("FixtureCase", json.loads(BENCHMARKS_FIXTURE.read_text()))
    cases_in = cast("list[FixtureCase]", benchmark_suite["cases"])
    module = ".".join(script.relative_to(ROOT).with_suffix("").parts)
    for kind, fixture in fixtures.items():
        suite = cast("FixtureCase", json.loads(fixture.read_text()))
        selected = [case for case in cases_in if not filters or case["name"] in filters]

        with ThreadPoolExecutor(max_workers=PARALLEL_WORKERS) as pool:
            futures = {
                (str(case["name"]), config_label(heuristic_name, cost_suffix, num_workers)): pool.submit(
                    run_config_external,
                    module,
                    fixture,
                    str(case["name"]),
                    ConfigRun(
                        kind,
                        heuristic_name,
                        cost_suffix,
                        num_workers,
                        BENCHMARKS_ROOT / str(case["domain_file"]),
                        BENCHMARKS_ROOT / str(case["task_file"]),
                        suite,
                        apply_limits=True,
                    ),
                )
                for case in selected
                for heuristic_name, cost_suffix, num_workers in configs
            }
            results = {key: future.result() for key, future in futures.items()}

        cases = [
            assemble_case(
                case, configs, {label: result for (name, label), result in results.items() if name == case["name"]}
            )
            for case in selected
        ]

        out = fixture if not filters else fixture.with_name(f"{fixture.name}.generated")
        suite_header = {key: value for key, value in suite.items() if key != "cases"}
        out.write_text(json.dumps({**suite_header, "cases": cases}, indent=4) + "\n")
        print(f"Wrote {out}")
