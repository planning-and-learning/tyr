# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Expected greedy invariant orders: tyr's own, recorded so that changes to the orders show up in review.

For every domain of ipc.json, synthesis.json and temporal.json, records the order under each composition of criteria
below over the synthesized invariants, in the invariant format of those fixtures. Random is left out: it is tested for
reproducibility.

Usage (from the repository root):
    python -m tests.support.generators.formalism.invariants.generate_orders
"""

from __future__ import annotations

import json
import re
from pathlib import Path
from typing import Any

import pypddl_datasets
from pypddl.formalism import ParserOptions

from pytyr.formalism import (
    Invariant,
    InvariantOrderCriterion,
    InvariantOrderOptions,
    Parser,
    compute_invariant_order_greedy,
    synthesize_invariants,
)

DATA = Path(__file__).resolve().parents[5] / "tests/support/data/formalism/invariants"
SOURCES = (DATA / "ipc.json", DATA / "synthesis.json", DATA / "temporal.json")
OUTPUT = DATA / "orders.json"
CRITERIA = {
    "min_stolen_predicates": InvariantOrderOptions(
        [
            InvariantOrderCriterion.MinStolenPredicates,
            InvariantOrderCriterion.MaxResidualAtoms,
            InvariantOrderCriterion.Lexicographic,
        ]
    ),
    "lexicographic": InvariantOrderOptions([InvariantOrderCriterion.Lexicographic]),
}


def as_fixture(invariant: Invariant) -> dict[str, Any]:
    atoms: list[dict[str, str | list[int]]] = []
    for atom in invariant.atoms():
        parameters: list[int] = []
        for term in atom.terms():
            match = re.fullmatch(r"ParameterPosition\((\d+)\)", str(term))
            if match is None:
                msg = f"invariant with a constant is not expressible in the fixture: {term}"
                raise ValueError(msg)
            parameters.append(int(match[1]))
        atoms.append({"predicate": str(atom.predicate().name()), "parameters": parameters})
    return {
        "num_rigid_variables": invariant.num_rigid_variables(),
        "num_counted_variables": invariant.num_counted_variables(),
        "atoms": atoms,
    }


def main() -> None:
    cases: list[dict[str, object]] = []
    for source in SOURCES:
        for case in json.loads(source.read_text())["cases"]:
            parser = Parser(str(pypddl_datasets.data_root() / case["domain_file"]), ParserOptions())
            invariants = synthesize_invariants(parser.formalism_domain())
            orders = {
                key: [as_fixture(invariant) for invariant in compute_invariant_order_greedy(invariants, options)]
                for key, options in CRITERIA.items()
            }
            cases.append({"name": case["name"], "domain_file": case["domain_file"], "orders": orders})
    OUTPUT.write_text(json.dumps({"cases": cases}, indent=4) + "\n")
    print(f"wrote {len(cases)} cases to {OUTPUT}")


if __name__ == "__main__":
    main()
