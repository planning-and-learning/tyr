# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Regenerate lifted bottom-up binding fixtures for the initial state.

Usage (from the repository root):
    python -m tests.support.generators.datalog.algorithms.lifted.generate_bottom_up [CASE ...]
"""

from __future__ import annotations

import gzip
import json
import sys
from collections.abc import Iterable
from dataclasses import dataclass
from pathlib import Path
from typing import Literal, TypedDict, cast

import pypddl_datasets
from pypddl.formalism import ParserOptions
from pyyggdrasil.execution import ExecutionContext

from pytyr import datalog
from pytyr.formalism import (
    LiftedPlanningTask,
    Parser,
    PredicateDerived,
    PredicateFluent,
    RowPredicateDerived,
    RowPredicateDerivedData,
    RowPredicateFluent,
    RowPredicateFluentData,
)
from pytyr.planning import lifted as planning

ROOT = Path(__file__).resolve().parents[6]
BENCHMARKS_ROOT = pypddl_datasets.data_root()
BENCHMARKS_FIXTURE = ROOT / "tests/support/data/planning/benchmarks.json"
FIXTURE = ROOT / "tests/support/data/datalog/algorithms/lifted/bottom_up.json.gz"

ConfigName = Literal[
    "applicable_action",
    "axiom_evaluator",
    "ground_task",
]
FixtureCase = dict[str, object]

CONFIGS: tuple[ConfigName, ...] = (
    "applicable_action",
    "axiom_evaluator",
    "ground_task",
)


class AtomBinding(TypedDict):
    objects: str


class PredicateAtoms(TypedDict):
    predicate: str
    arity: int
    bindings: list[AtomBinding]


Workspace = datalog.lifted.UnannotatedProgramWorkspace


@dataclass(frozen=True)
class Context:
    execution_context: ExecutionContext
    task: planning.Task


Row = RowPredicateFluent | RowPredicateDerived


def predicate_rows(
    program: datalog.lifted.Program, workspace: Workspace
) -> list[tuple[PredicateFluent | PredicateDerived, list[Row]]]:
    """The rows `workspace` holds of each fluent, then each derived, predicate of `program`.

    Predicates come by ascending index.
    """
    result: list[tuple[PredicateFluent | PredicateDerived, list[Row]]] = []
    fluent_fact_sets = workspace.facts.fact_sets.fluent
    result.extend(
        (predicate, list(fluent_fact_sets.rows(predicate)))
        for predicate in sorted(program.program().fluent_predicates(), key=lambda predicate: int(predicate.index()))
    )
    derived_fact_sets = workspace.facts.fact_sets.derived
    result.extend(
        (predicate, list(derived_fact_sets.rows(predicate)))
        for predicate in sorted(program.program().derived_predicates(), key=lambda predicate: int(predicate.index()))
    )
    return result


def parse_task(domain_file: Path, task_file: Path) -> LiftedPlanningTask:
    parser_options = ParserOptions()
    parser_options.add_action_costs = True
    parser = Parser(str(domain_file), parser_options)
    return parser.parse_task(str(task_file), parser_options)


def make_context(domain_file: Path, task_file: Path) -> Context:
    execution_context = ExecutionContext(1)
    task = planning.Task(parse_task(domain_file, task_file))
    return Context(execution_context, task)


def binding_objects(row: Row) -> str:
    """The row's objects as ``[a, b]``, by name (as the C++ test prints them)."""
    return "[" + ", ".join(str(item.name()) for item in row.resolve_objects()) + "]"


def atoms_by_predicate(
    program: datalog.lifted.Program,
    workspace: Workspace,
    effect_programs: planning.ApplicableActionProgram | planning.GroundTaskProgram | None = None,
) -> list[PredicateAtoms]:
    """The fluent and derived atoms by predicate.

    The predicates of the conditional effects of `effect_programs` are left out.

    Those predicates are internal to the action and ground task programs; the solver test leaves them out the same way.
    """
    effect_predicates: set[str] = (
        set()
        if effect_programs is None
        else {predicate.name() for predicate in effect_programs.conditional_effect_to_predicate_mapping().values()}
    )
    result: list[PredicateAtoms] = []
    for predicate, rows in predicate_rows(program, workspace):
        if predicate.name() in effect_predicates:
            continue
        bindings: list[AtomBinding] = [{"objects": binding_objects(row)} for row in rows]
        result.append(
            {
                "predicate": predicate.name(),
                "arity": predicate.arity(),
                "bindings": bindings,
            }
        )
    return result


def solve_program(
    execution_context: ExecutionContext,
    program: datalog.lifted.Program,
    input_rows: Iterable[Row] = (),
) -> Workspace:
    workspace = Workspace(program)
    # The rows come from another program: copied into this workspace's repository, under this program's predicates.
    repository = workspace.workspace_repository
    fluent_predicates = {predicate.name(): predicate for predicate in program.program().fluent_predicates()}
    derived_predicates = {predicate.name(): predicate for predicate in program.program().derived_predicates()}
    for row in input_rows:
        name = row.relation().name()
        if isinstance(row, RowPredicateDerived):
            data = RowPredicateDerivedData(derived_predicates[name].index(), row.values())
            workspace.facts.fact_sets.derived.insert(repository.insert(data)[0])
        else:
            data = RowPredicateFluentData(fluent_predicates[name].index(), row.values())
            workspace.facts.fact_sets.fluent.insert(repository.insert(data)[0])

    execution = datalog.lifted.UnannotatedProgramExecutionContext(workspace)
    datalog.lifted.compute_model(execution, execution_context)
    return workspace


def run_config(context: Context, config: ConfigName) -> list[PredicateAtoms]:
    match config:
        case "axiom_evaluator":
            program = planning.AxiomEvaluatorProgram(context.task.formalism_task())
            datalog_program = program.datalog_program()
            if len(datalog_program.program().rules()) == 0:
                return []
            return atoms_by_predicate(datalog_program, solve_program(context.execution_context, datalog_program))
        case "applicable_action":
            axiom_program = planning.AxiomEvaluatorProgram(context.task.formalism_task())
            axiom_datalog_program = axiom_program.datalog_program()
            axiom_rows: list[Row] = []
            if len(axiom_datalog_program.program().rules()) != 0:
                axiom_workspace = solve_program(context.execution_context, axiom_datalog_program)
                axiom_rows = [row for _, rows in predicate_rows(axiom_datalog_program, axiom_workspace) for row in rows]
            program = planning.ApplicableActionProgram(context.task.formalism_task())
            datalog_program = program.datalog_program()
            return atoms_by_predicate(
                datalog_program, solve_program(context.execution_context, datalog_program, axiom_rows), program
            )
        case "ground_task":
            program = planning.GroundTaskProgram(context.task.formalism_task())
            datalog_program = program.datalog_program()
            workspace = solve_program(context.execution_context, datalog_program)
            return atoms_by_predicate(datalog_program, workspace, program)


def generate_case(case: FixtureCase) -> FixtureCase:
    domain_file = BENCHMARKS_ROOT / str(case["domain_file"])
    task_file = BENCHMARKS_ROOT / str(case["task_file"])
    context = make_context(domain_file, task_file)
    return {
        "name": case["name"],
        "domain_file": case["domain_file"],
        "task_file": case["task_file"],
        "configs": {config: {"atoms": run_config(context, config)} for config in CONFIGS},
    }


def main() -> None:
    filters = set(sys.argv[1:])
    suite = cast("FixtureCase", json.loads(gzip.decompress(FIXTURE.read_bytes())))
    benchmarks = cast("FixtureCase", json.loads(BENCHMARKS_FIXTURE.read_text()))
    cases_in = cast("list[FixtureCase]", benchmarks["cases"])
    cases: list[FixtureCase] = []

    for case in cases_in:
        if filters and case["name"] not in filters:
            continue
        print(f"Generating lifted::bottom_up :: {case['name']}", flush=True)
        cases.append(generate_case(case))

    if not filters:
        keys = ("name", "domain_file", "task_file")
        expected_cases = [tuple(case[key] for key in keys) for case in cases_in]
        generated_cases = [tuple(case[key] for key in keys) for case in cases]
        if generated_cases != expected_cases:
            msg = "generated bottom-up cases do not match the benchmark manifest"
            raise RuntimeError(msg)

    output = FIXTURE if not filters else FIXTURE.with_name(f"{FIXTURE.stem}.generated{FIXTURE.suffix}")
    header = {key: value for key, value in suite.items() if key != "cases"}
    payload = (json.dumps({**header, "cases": cases}, indent=4) + "\n").encode()
    with output.open("wb") as file, gzip.GzipFile(filename="", mode="wb", fileobj=file, mtime=0) as compressed:
        compressed.write(payload)
    print(f"Wrote {output}")


if __name__ == "__main__":
    main()
