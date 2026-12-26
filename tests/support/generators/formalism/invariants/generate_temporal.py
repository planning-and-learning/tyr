# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Expected invariants of the temporal test domains: tyr's own, recorded so that changes show up in review.

Fast Downward's balance check does not read durative actions, so unlike synthesis.json these are not proven by it. Their
soundness is tested instead by the ground task, whose variables are these invariants' groups, reaching the lifted task's
states (python/tests/planning/environments/deterministic/successors/test_temporal_successors.py). A domain tyr does not
parse is left out.

Usage (from the repository root):
    python -m tests.support.generators.formalism.invariants.generate_temporal
"""

from __future__ import annotations

import json

import pypddl_datasets
from pypddl.formalism import ParserOptions
from tests.support.generators.formalism.invariants.generate_orders import DATA, as_fixture

from pytyr.formalism import Parser, synthesize_invariants

OUTPUT = DATA / "temporal.json"


def main() -> None:
    root = pypddl_datasets.data_root()
    cases: list[dict[str, object]] = []
    for directory in sorted((root / "temporal/tests").iterdir()):
        domain_file = directory / "domain.pddl"
        try:
            parser = Parser(str(domain_file), ParserOptions())
        except ValueError as error:
            print(f"skipped {directory.name}: {error}")
            continue
        cases.append(
            {
                "name": f"temporal/{directory.name}",
                "domain_file": domain_file.relative_to(root).as_posix(),
                "task_file": (directory / "test-1.pddl").relative_to(root).as_posix(),
                "invariants": [as_fixture(invariant) for invariant in synthesize_invariants(parser.formalism_domain())],
            }
        )
    OUTPUT.write_text(json.dumps({"cases": cases}, indent=4) + "\n")
    print(f"Wrote {OUTPUT}: {len(cases)} cases")


if __name__ == "__main__":
    main()
