# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Regenerate the initial successors fixture.

For each test task of the five suites (classical, numeric, nondeterministic, probabilistic, temporal), the successors
of its initial node as the generator writes them (for_each_successor), lifted and ground each, serialized by
yggdrasil's dictionaries in the generator's order (it is deterministic): each successor a reference into the tables,
and the tables (the same as tests/unit/planning/successors/initial_successor_tables.hpp registers). A task tyr does
not parse yet is skipped with the parser's reason; a slow task (SLOW) is left out.

Usage (from the repository root):
    python -m tests.support.generators.planning.successors.generate_initial_successors [name ...]
"""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path
from types import ModuleType
from typing import Any

import pypddl_datasets
from pypddl.formalism import ParserOptions
from pyyggdrasil.execution import ExecutionContext
from pyyggdrasil.serialization import Dictionaries

from pytyr import formalism, planning
from pytyr.planning import ground, lifted

ROOT = Path(__file__).resolve().parents[5]
FIXTURE = ROOT / "tests/support/data/planning/successors/initial_successors.json"
SUITES = ("classical", "numeric", "nondeterministic", "probabilistic", "temporal")
# Left out: their ground and lifted initial successors take longer than 3 s in a Debug build (mostly grounding).
SLOW = {
    "temporal/ipc2002-depots-time-hand-coded",
    "temporal/ipc2002-depots-time-simple-hand-coded",
    "temporal/ipc2002-driverlog-time-hand-coded",
    "temporal/ipc2002-driverlog-time-simple-hand-coded",
    "temporal/ipc2002-satellite-time-hand-coded",
    "temporal/ipc2002-satellite-time-simple-hand-coded",
    "temporal/ipc2008-sokoban-temporal-satisficing-strips",
    "temporal/ipc2011-sokoban-temporal-satisficing",
    "temporal/ipc2011-storage-temporal-satisficing",
    "temporal/ipc2014-storage-temporal-satisficing",
}
# A successor of the general environment's enumeration: the builder of its kind.
SuccessorBuilder = (
    ground.deterministic.SuccessorBuilder
    | ground.nondeterministic.SuccessorBuilder
    | ground.probabilistic.SuccessorBuilder
    | ground.general.SuccessorBuilder
    | lifted.deterministic.SuccessorBuilder
    | lifted.nondeterministic.SuccessorBuilder
    | lifted.probabilistic.SuccessorBuilder
    | lifted.general.SuccessorBuilder
)


def register_tables(module: ModuleType, dictionaries: Dictionaries) -> None:
    """The fixture's tables, as initial_successor_tables.hpp registers them."""
    dictionaries.register_table(module.general.SuccessorBuilderView, "successors", "S")
    dictionaries.register_table(module.deterministic.SuccessorBuilderView, "deterministic_successors", "Z")
    dictionaries.register_table(module.nondeterministic.SuccessorBuilderView, "nondeterministic_successors", "Y")
    dictionaries.register_table(module.probabilistic.SuccessorBuilderView, "probabilistic_successors", "X")
    dictionaries.register_table(module.TransitionVariantBuilderView, "labels", "L")
    dictionaries.register_table(module.ActionTransitionBuilderView, "action_transitions", "P")
    dictionaries.register_table(module.EndTransitionBuilderView, "end_transitions", "E")
    dictionaries.register_table(module.TimedLiteralTransitionBuilderView, "timed_literal_transitions", "M")
    dictionaries.register_table(module.InitialTransitionBuilderView, "initial_transitions", "I")
    dictionaries.register_table(formalism.RowActionVariantLifted, "bindings", "B")
    dictionaries.register_table(formalism.RowActionVariantLiftedBuilderView, "built_bindings", "b")
    dictionaries.register_table(formalism.ActionVariantLifted, "actions", "A", fields=["name"])
    dictionaries.register_table(formalism.Object, "objects", "o", fields=["name"])
    dictionaries.register_table(formalism.FDRVariableFluent, "variables", "v", fields=["atoms"])
    dictionaries.register_table(formalism.AtomGroundFluent, "fluent_atoms", "f", fields=["row"])
    dictionaries.register_table(formalism.RowPredicateFluent, "fluent_atom_rows", "r")
    dictionaries.register_table(formalism.PredicateFluent, "predicates", "p", fields=["name"])
    dictionaries.register_table(module.general.DistributionBuilderView, "distributions", "D")
    dictionaries.register_table(module.general.OutcomeNodeBuilderView, "outcomes", "O")
    dictionaries.register_table(module.nondeterministic.OutcomeNodeBuilderView, "nondeterministic_outcomes", "U")
    dictionaries.register_table(module.probabilistic.OutcomeNodeBuilderView, "probabilistic_outcomes", "V")
    dictionaries.register_table(module.NodeBuilderView, "nodes", "N")
    # A state and its storages, built (as the generator writes them).
    dictionaries.register_table(module.StateBuilderView, "states", "s")
    dictionaries.register_table(module.FactStorageBuilderView, "fact_storages", "F")
    dictionaries.register_table(module.AtomStorageBuilderView, "atom_storages", "a")
    dictionaries.register_table(module.NumericStorageBuilderView, "numeric_storages", "n")
    dictionaries.register_table(planning.TimelineBuilderView, "timelines", "T")
    dictionaries.register_table(planning.FrontierBuilderView, "frontiers", "R")
    dictionaries.register_table(planning.OpenAction, "open_actions", "Q")
    dictionaries.register_table(planning.EnabledEffect, "enabled_effects", "q")
    dictionaries.register_table(planning.TemporalNetworkBuilderView, "networks", "W")
    dictionaries.register_table(planning.TemporalNetworkRow, "network_rows", "w")


def serialized_initial_successors(module: ModuleType, task: ground.Task | lifted.Task) -> dict[str, Any]:
    execution = ExecutionContext(1)
    repository = module.StateRepository(task)
    evaluator = module.AxiomEvaluator(task, execution)
    generator = module.SuccessorGenerator(task, execution)
    node = repository.initial_node(evaluator)
    dictionaries = Dictionaries()
    register_tables(module, dictionaries)
    # The environment's successors (builders, each of its kind), their states closed under the axioms and none
    # registered, each kept.
    successors: list[Any] = []

    def keep(successor: SuccessorBuilder) -> None:
        # The axiom step, without interning: a transition whose outcomes all fail there is not applicable.
        evaluator.extend(successor, repository)
        if generator.applicable(successor, repository):
            successors.append(successor.view(repository).clone())

    module.general.Environment(generator, repository, evaluator).for_each_successor(node, keep)
    serialized = [dictionaries.serialize(successor) for successor in successors]
    tables = dictionaries.tables()
    # An empty range of due literals needs only its first position in this fixture.
    for row in tables["timelines"]["rows"]:
        if row["due_timed_literals_end"] == row["next_timed_literal"]:
            del row["due_timed_literals_end"]
    return {"successors": serialized, "tables": tables}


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
    result = task.instantiate_ground_task(ExecutionContext(1))
    if result.status != lifted.GroundTaskInstantiationStatus.SUCCESS:
        message = f"{case['name']}: the ground task is unsolvable, it has no initial successors"
        raise RuntimeError(message)
    return {
        **case,
        "lifted": serialized_initial_successors(lifted, task),
        "ground": serialized_initial_successors(ground, result.task),
    }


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
    # An infinite number (a temporal network's unbounded distance) written as boost.json writes it (1e99999), which both
    # parsers read back as infinite.
    text = re.sub(r"(?<=[\s\[:,])(-?)Infinity(?=[\s\],}])", r"\g<1>1e99999", json.dumps({"cases": cases}, indent=4))
    out.write_text(text + "\n")
    print(f"Wrote {out}")


if __name__ == "__main__":
    main()
