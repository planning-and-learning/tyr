# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Regenerate the message vocabulary fixture.

For each test task of the five suites, what distributed search's messages refer to by index, in index order (the C++
message_vocabulary): the ground task's fluent FDR variables (their atoms) and fluent function terms, the lifted task's
fluent predicates and objects. Processes must number them alike; the fixture pins the numbering across runs and
platforms. A task tyr does not parse yet is skipped with the parser's reason; a slow task (SLOW) is left out.

Usage (from the repository root):
    python -m tests.support.generators.planning.algorithms.generate_message_vocabulary [name ...]
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

import pypddl_datasets
from pypddl.formalism import ParserOptions
from tests.support.generators.planning.successors.generate_initial_successors import SLOW, SUITES

from pytyr import formalism
from pytyr.planning import lifted

ROOT = Path(__file__).resolve().parents[5]
FIXTURE = ROOT / "tests/support/data/planning/algorithms/message_vocabulary.json"


def lifted_vocabulary(task: formalism.TaskLifted) -> list[str]:
    domain = task.domain()
    lines = [f"p{predicate.index().value} {predicate}" for predicate in domain.fluent_predicates()]
    lines += [f"o{obj.index().value} {obj}" for obj in domain.constants()]
    lines += [f"o{obj.index().value} {obj}" for obj in task.objects()]
    return lines


def ground_vocabulary(task: formalism.TaskGround) -> list[str]:
    lines = [
        f"v{variable.index().value} {'|'.join(str(atom) for atom in variable.atoms())}"
        for variable in task.fluent_variables()
    ]
    lines += [f"f{value.fterm().index().value} {value.fterm()}" for value in task.fluent_fterm_values()]
    return lines


def generate_case(suite: str, domain_dir: Path) -> dict[str, object]:
    root = pypddl_datasets.data_root()
    case: dict[str, object] = {
        "name": f"{suite}/{domain_dir.name}",
        "domain_file": str((domain_dir / "domain.pddl").relative_to(root)),
        "task_file": str((domain_dir / "test-1.pddl").relative_to(root)),
    }
    options = ParserOptions()
    try:
        formalism_task = formalism.Parser(str(domain_dir / "domain.pddl"), options).parse_task(
            str(domain_dir / "test-1.pddl"), options
        )
    except ValueError as error:
        case["skipped"] = str(error)
        return case
    task = lifted.Task(formalism_task)
    result = task.instantiate_ground_task(lifted.GroundTaskInstantiationOptions(disable_goal_relevance=True))
    if result.status != lifted.GroundTaskInstantiationStatus.SUCCESS:
        message = f"{case['name']}: the ground task is unsolvable"
        raise RuntimeError(message)
    return {**case, "lifted": lifted_vocabulary(task.task()), "ground": ground_vocabulary(result.task.task())}


def main() -> None:
    filters = set(sys.argv[1:])
    root = pypddl_datasets.data_root()
    cases: list[dict[str, object]] = []
    for suite in SUITES:
        for domain_dir in sorted((root / suite / "tests").iterdir()):
            name = f"{suite}/{domain_dir.name}"
            if name in SLOW or (filters and name not in filters):
                continue
            print(f"Generating {name}", flush=True)
            cases.append(generate_case(suite, domain_dir))
    out = FIXTURE if not filters else FIXTURE.with_name(f"{FIXTURE.name}.generated")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({"cases": cases}, indent=4) + "\n")
    print(f"Wrote {out}")


if __name__ == "__main__":
    main()
