# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

"""Lab parser for the search statistics that the planner prints."""

import math
import re
from collections.abc import MutableMapping
from typing import Any

from lab import tools
from lab.parser import Parser
from lab.reports import Attribute, arithmetic_mean, geometric_mean

FLOAT = r"([-+]?(?:(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?|inf))"
WORKER_FIELDS = (
    r"idle=(\d+) ns",
    r"expanded=(\d+)",
    r"generated=(\d+)",
    r"deadends=(\d+)",
    r"pruned=(\d+)",
    r"registered=(\d+)",
    r"state_storage=(\d+) bytes",
)
WORKER_STATISTICS = re.compile(rf"^\[Search\] Worker (\d+): {', '.join(WORKER_FIELDS)}$", re.MULTILINE)
WORKER_COMMUNICATION_STATISTICS = re.compile(
    r"^\[Search\] Worker (\d+) communication: generated_candidates=(\d+), transferred_candidates=(\d+)$",
    re.MULTILINE,
)

REPOSITORY_STATISTICS = re.compile(r"^\[Repository\] (\w+): count=(\d+), memory=(\d+) bytes$", re.MULTILINE)
# The record types whose counts have a property of their own.
REPOSITORY_COUNTS = {
    "num_objects": "Object",
    "num_fluent_atoms": "AtomGroundFluent",
    "num_derived_atoms": "AtomGroundDerived",
    "num_fluent_fterms": "FunctionTermGroundFluent",
}
# The blocks that states are packed into.
BITS_PER_BLOCK = 32

SEARCH_RESULT_PLAN = re.compile(rf"^SearchResult\(status=\w+, plan_length=(\d+), plan_cost={FLOAT}\)$", re.MULTILINE)

# Lab run properties: a mapping from attribute names to the untyped values Lab stores.
# Lab run properties: values of whatever type each pattern or function stored.
Props = MutableMapping[str, Any]
WorkerRows = list[tuple[int, ...]]


def parse_worker_rows(pattern: re.Pattern[str], content: str, props: Props) -> tuple[WorkerRows, int, list[int] | None]:
    """Parse the per-worker rows matching `pattern`, sorted by worker index.

    Returns:
        The rows, the expected number of workers, and the parsed worker indices if they are not exactly
        0 to the expected number of workers minus one, otherwise None.
    """
    rows = sorted((tuple(map(int, match)) for match in pattern.findall(content)), key=lambda values: values[0])
    expected_workers = props.get("num_shared_search_workers", len(rows))
    indices = [values[0] for values in rows]
    unexpected_indices = indices if indices != list(range(expected_workers)) else None
    return rows, expected_workers, unexpected_indices


def process_invalid(_content: str, props: Props) -> None:
    """Set `invalid` to 1 if the plan was reported invalid, otherwise 0."""
    props["invalid"] = int("invalid" in props)


def process_unsolvable(_content: str, props: Props) -> None:
    """Set `unsolvable` to 1 if the task was reported unsolvable, otherwise 0."""
    props["unsolvable"] = int("unsolvable" in props)


def add_search_time_s(_content: str, props: Props) -> None:
    """Convert the search time to seconds."""
    if "search_time_ns" in props:
        props["search_time_s"] = props["search_time_ns"] / 1_000_000_000


def add_idle_time_s(_content: str, props: Props) -> None:
    """Convert the idle worker time to seconds."""
    if "idle_time_ns" in props:
        props["idle_time_s"] = props["idle_time_ns"] / 1_000_000_000


def parse_worker_statistics(content: str, props: Props) -> None:
    """Store the per-worker search statistics as lists and derive the worker utilizations."""
    matches, _, unexpected_indices = parse_worker_rows(WORKER_STATISTICS, content, props)
    if not matches:
        if props.get("num_shared_search_workers", 0) and any(
            name in props
            for name in ("search_time_ns", "num_expanded", "num_generated_successors", "num_deadends", "num_pruned")
        ):
            tools.add_unexplained_error(props, "Unexpected search worker indices: []")
        return

    if unexpected_indices is not None:
        tools.add_unexplained_error(props, f"Unexpected search worker indices: {unexpected_indices}")
        return

    names = (
        "worker_idle_time_ns",
        "worker_num_expanded",
        "worker_num_generated_successors",
        "worker_num_deadends",
        "worker_num_pruned",
        "worker_num_registered_states",
        "worker_state_storage_memory_usage_bytes",
    )
    for offset, name in enumerate(names, start=1):
        props[name] = [values[offset] for values in matches]

    if props.get("search_time_ns", 0) > 0:
        props["worker_utilizations"] = [
            max(0.0, min(1.0, 1.0 - idle / props["search_time_ns"])) for idle in props["worker_idle_time_ns"]
        ]


def store_worker_communication(matches: WorkerRows, aggregate_names: tuple[str, str], props: Props) -> bool:
    """Store the per-worker candidate counts and check them against the aggregates.

    Returns:
        False if the worker rows are inconsistent, so that no further statistics should be derived.
    """
    generated_candidates = [values[1] for values in matches]
    transferred_candidates = [values[2] for values in matches]
    if any(
        transferred_count > generated_count
        for generated_count, transferred_count in zip(generated_candidates, transferred_candidates, strict=True)
    ):
        tools.add_unexplained_error(props, "Transferred candidates exceed generated candidates for a worker")
        return False

    props["worker_num_generated_candidates"] = generated_candidates
    props["worker_num_transferred_candidates"] = transferred_candidates
    props["worker_communication_overheads"] = [
        transferred_count / generated_count if generated_count else 0.0
        for generated_count, transferred_count in zip(generated_candidates, transferred_candidates, strict=True)
    ]

    totals = (sum(generated_candidates), sum(transferred_candidates))
    for name, total in zip(aggregate_names, totals, strict=True):
        if name in props and props[name] != total:
            tools.add_unexplained_error(props, f"Communication aggregate does not match worker values: {name}")
        else:
            props[name] = total
    return True


def parse_communication_statistics(content: str, props: Props) -> None:
    """Store the per-worker candidate counts and derive the communication overhead."""
    matches, expected_workers, unexpected_indices = parse_worker_rows(WORKER_COMMUNICATION_STATISTICS, content, props)
    aggregate_names = ("num_generated_candidates", "num_transferred_candidates")
    if expected_workers and not matches and any(name in props for name in aggregate_names):
        tools.add_unexplained_error(props, "Missing communication worker statistics")
        return

    if matches:
        if unexpected_indices is not None:
            tools.add_unexplained_error(props, f"Unexpected communication worker indices: {unexpected_indices}")
            return
        if not store_worker_communication(matches, aggregate_names, props):
            return

    present_aggregates = [name in props for name in aggregate_names]
    if any(present_aggregates) and not all(present_aggregates):
        tools.add_unexplained_error(props, "Incomplete communication aggregate statistics")
        return
    if not all(present_aggregates):
        return

    generated_candidates = props["num_generated_candidates"]
    transferred_candidates = props["num_transferred_candidates"]
    if transferred_candidates > generated_candidates:
        tools.add_unexplained_error(props, "Transferred candidates exceed generated candidates")
        return

    overhead = transferred_candidates / generated_candidates if generated_candidates else 0.0
    if "communication_overhead" in props and not math.isclose(
        props["communication_overhead"], overhead, rel_tol=1e-9, abs_tol=1e-12
    ):
        tools.add_unexplained_error(
            props, "Communication overhead does not match generated and transferred candidate counts"
        )
    props["communication_overhead"] = overhead


def add_total_time_s(_content: str, props: Props) -> None:
    """Convert the total time to seconds."""
    if "total_time_ns" in props:
        props["total_time_s"] = props["total_time_ns"] / 1_000_000_000


def add_time_before_search_s(_content: str, props: Props) -> None:
    """Convert the time until the search started to seconds."""
    if "time_before_search_ns" in props:
        props["time_before_search_s"] = props["time_before_search_ns"] / 1_000_000_000


def add_preprocessing_time_s(_content: str, props: Props) -> None:
    """Derive the time spent before the search, in seconds."""
    if "total_time_ns" in props and "search_time_ns" in props:
        props["preprocessing_time_s"] = (props["total_time_ns"] - props["search_time_ns"]) / 1_000_000_000


def add_search_time_ms_per_expanded(_content: str, props: Props) -> None:
    """Derive the search time per expanded state, in milliseconds."""
    if "search_time_ns" in props and "num_expanded" in props and props["num_expanded"] > 0:
        props["search_time_ms_per_expanded"] = props["search_time_ns"] / 1_000_000 / props["num_expanded"]


def add_memory_mb(_content: str, props: Props) -> None:
    """Convert the peak memory usage to megabytes."""
    if "peak_memory_usage_bytes" in props:
        props["memory_mb"] = props["peak_memory_usage_bytes"] / 1_000_000


def add_plan_of_result(content: str, props: Props) -> None:
    """Take the length and the cost of the plan from the search's result where its log has no plan (IW's)."""
    match = SEARCH_RESULT_PLAN.search(content)
    if match:
        props.setdefault("length", int(match.group(1)))
        props.setdefault("cost", float(match.group(2)))


def add_coverage(_content: str, props: Props) -> None:
    """Set `coverage` to 1 if the task was solved or proven unsolvable, otherwise 0."""
    if "length" in props or props.get("unsolvable", 0):
        props["coverage"] = 1
    else:
        props["coverage"] = 0


def add_out_of_memory(content: str, props: Props) -> None:
    """Set `out_of_memory` to 1 if the error log reports a failed allocation, otherwise 0."""
    props["out_of_memory"] = int("std::bad_alloc" in content)


def add_out_of_time(content: str, props: Props) -> None:
    """Set `out_of_time` to 1 if the driver log reports an exceeded time limit, otherwise 0."""
    props["out_of_time"] = int(bool(re.search(r"exceeded (?:CPU|wall-clock) time limit:", content)))


# Each Lab pattern: the property name, the regex capturing its value, and the type of the value.
SEARCH_PATTERNS: tuple[tuple[str, str, type[float | int | str]], ...] = (
    ("cost", rf"\[.*\] Plan cost: {FLOAT}", float),
    ("length", r"\[.*\] Plan length: (\d+)", int),
    ("initial_h_value", rf"\[.*\] Start node h_value: {FLOAT}", float),
    ("initial_f_value", rf"\[.*\] Start node f_value: {FLOAT}", float),
    ("num_shared_search_workers", r"\[INPUT\] Num shared search workers: (\d+)", int),
    ("state_ownership", r"\[INPUT\] State ownership: (distributed|shared)", str),
    ("dist_hash_mode", r"\[INPUT\] Distribution hash mode: (random|lmcut)", str),
    ("layer_synchronization", r"\[INPUT\] Layer synchronization: (barrier|none)", str),
    ("num_distributed_search_workers", r"\[INPUT\] Num distributed search workers: (\d+)", int),
    ("random_seed", r"\[INPUT\] Random seed: (\d+)", int),
    ("shuffle_successors", r"\[INPUT\] Shuffle successors: ([01])", int),
    ("instantiate_ground_task", r"\[INPUT\] Instantiate ground task: ([01])", int),
    ("disable_invariant_synthesis", r"\[INPUT\] Disable invariant synthesis: ([01])", int),
    ("disable_goal_relevance", r"\[INPUT\] Disable goal relevance: ([01])", int),
    ("disable_rule_splitting", r"\[INPUT\] Disable rule splitting: ([01])", int),
    ("disable_positive_normal_form", r"\[INPUT\] Disable positive normal form: ([01])", int),
    ("heuristic_type", r"\[INPUT\] Heuristic type: (\S+)", str),
    ("heuristic_cost_type", r"\[INPUT\] Heuristic cost type: (unit|general)", str),
    ("search_cost_type", r"\[INPUT\] Search cost type: (unit|general)", str),
    ("use_preferred_actions", r"\[INPUT\] Use preferred actions: ([01])", int),
    ("verbosity", r"\[INPUT\] Verbosity: (\d+)", int),
    # The limits: absent where there is none.
    ("max_time_s", r"\[INPUT\] Max time in seconds: (\d+)", int),
    ("max_arity", r"\[INPUT\] Max arity: (\d+)", int),
    ("max_num_states", r"\[INPUT\] Max num states: (\d+)", int),
    ("max_num_subsearches", r"\[INPUT\] Max num subsearches: (\d+)", int),
    ("search_status", r"SearchResult\(status=(\w+)", str),
    ("solution_arity", r"\[IW\] Solution arity: (\d+)", int),
    ("maximum_effective_width", r"\[SIW\] Maximum effective width: (\d+)", int),
    ("average_effective_width", rf"\[SIW\] Average effective width: {FLOAT}", float),
    ("num_solved_subsearches", r"\[SIW\] Number of solved subsearches: (\d+)", int),
    ("num_fluent_variables", r"\[Task\] Number of fluent variables: (\d+)", int),
    ("static_bits_per_state", r"\[Task\] Static bits per state: (\d+)", int),
    ("fluent_bits_per_state", r"\[Task\] Fluent bits per state: (\d+)", int),
    ("derived_bits_per_state", r"\[Task\] Derived bits per state: (\d+)", int),
    ("numeric_bits_per_state", r"\[Task\] Numeric bits per state: (\d+)", int),
    ("search_time_ms", r"\[Search\] Search time: (\d+) ms", int),
    ("search_time_ns", r"\[Search\] Search time: \d+ ms \((\d+) ns\)", int),
    ("idle_time_ms", r"\[Search\] Idle worker time: (\d+) ms", int),
    ("idle_time_ns", r"\[Search\] Idle worker time: \d+ ms \((\d+) ns\)", int),
    ("worker_utilization", rf"\[Search\] Worker utilization: {FLOAT}", float),
    ("num_expanded", r"\[Search\] Number of expanded states: (\d+)", int),
    ("num_queue_pops", r"\[Search\] Number of queue pops: (\d+)", int),
    ("num_generated_successors", r"\[Search\] Number of generated successors: (\d+)", int),
    ("num_deadends", r"\[Search\] Number of dead-end states: (\d+)", int),
    ("num_pruned", r"\[Search\] Number of pruned states: (\d+)", int),
    ("num_generated_candidates", r"\[Search\] Number of generated candidates: (\d+)", int),
    ("num_transferred_candidates", r"\[Search\] Number of transferred candidates: (\d+)", int),
    ("communication_overhead", rf"\[Search\] Communication overhead: {FLOAT}", float),
    ("num_registered_states", r"\[Search\] Number of registered states: (\d+)", int),
    ("search_state_storage_memory_usage_bytes", r"\[Search\] State storage memory usage: (\d+) bytes", int),
    ("search_action_bindings_memory_usage_bytes", r"\[Search\] Action bindings memory usage: (\d+) bytes", int),
    ("search_predicate_bindings_memory_usage_bytes", r"\[Search\] Predicate bindings memory usage: (\d+) bytes", int),
    ("search_axiom_bindings_memory_usage_bytes", r"\[Search\] Axiom bindings memory usage: (\d+) bytes", int),
    ("search_function_bindings_memory_usage_bytes", r"\[Search\] Function bindings memory usage: (\d+) bytes", int),
    ("num_expanded_until_last_snapshot", r"\[Search\] Number of expanded states at last snapshot: (\d+)", int),
    (
        "num_generated_successors_until_last_snapshot",
        r"\[Search\] Number of generated successors at last snapshot: (\d+)",
        int,
    ),
    (
        "num_generated_candidates_until_last_snapshot",
        r"\[Search\] Number of generated candidates at last snapshot: (\d+)",
        int,
    ),
    (
        "num_transferred_candidates_until_last_snapshot",
        r"\[Search\] Number of transferred candidates at last snapshot: (\d+)",
        int,
    ),
    ("num_deadends_until_last_snapshot", r"\[Search\] Number of deadend states at last snapshot: (\d+)", int),
    ("num_pruned_until_last_snapshot", r"\[Search\] Number of pruned states at last snapshot: (\d+)", int),
    ("peak_memory_usage_before_search_bytes", r"\[Task\] Peak memory usage before search: (\d+) bytes", int),
    ("time_before_search_ns", r"\[Task\] Time before search: \d+ ms \((\d+) ns\)", int),
    ("total_time_ms", r"\[Total\] Total time: (\d+) ms", int),
    ("total_time_ns", r"\[Total\] Total time: \d+ ms \((\d+) ns\)", int),
    ("num_stored_states", r"\[StateRepository\] \w+: count=(\d+), memory=\d+ bytes", int),
    ("states_memory_usage_bytes", r"\[StateRepository\] \w+: count=\d+, memory=(\d+) bytes", int),
    ("peak_memory_usage_bytes", r"\[Total\] Peak memory usage: (\d+) bytes", int),
    ("unsolvable", r"(Task is unsolvable!)", str),
    ("invalid", r"(Plan invalid)", str),
)


def rename_retained_plan_states(_content: str, props: Props) -> None:
    """Name the stored states after what they are: workers searching in parallel keep only the plan's here."""
    if props.get("num_shared_search_workers", 1) > 1 and "states_memory_usage_bytes" in props:
        props["retained_plan_states_memory_usage_bytes"] = props.pop("states_memory_usage_bytes")
        props["num_retained_plan_states"] = props.pop("num_stored_states")


def parse_repository(content: str, props: Props) -> None:
    """Store how many records of each type the repository holds and their memory, by type; it reports no empty type."""
    rows = REPOSITORY_STATISTICS.findall(content)
    if not rows:
        return
    counts = {name: int(count) for name, count, _ in rows}
    memory = {name: int(num_bytes) for name, _, num_bytes in rows}
    props["repository_num_records_by_type"] = counts
    props["repository_memory_usage_bytes_by_type"] = memory
    props["repository_memory_usage_bytes"] = sum(memory.values())
    for name, record_type in REPOSITORY_COUNTS.items():
        props[name] = counts.get(record_type, 0)


def add_packed_state_bytes(_content: str, props: Props) -> None:
    """Derive the size of a densely packed ground state: fluent and derived bits in whole blocks each, and numbers."""
    names = ("fluent_bits_per_state", "derived_bits_per_state", "numeric_bits_per_state")
    if all(name in props for name in names):
        fluent, derived, numeric = (props[name] for name in names)
        blocks = math.ceil(fluent / BITS_PER_BLOCK) + math.ceil(derived / BITS_PER_BLOCK)
        props["packed_state_bytes"] = (blocks * BITS_PER_BLOCK + numeric) // 8


class SearchParser(Parser):
    """Parse the search statistics of the planner log into Lab run properties.

    Example log excerpt::

        [GBFS] Search started.
        [GBFS] Start node h_value: 3
        [GBFS] New best h_value: 2 with num expanded states 3 and num generated successors 5 (0 ms)
        [GBFS] New best h_value: 1 with num expanded states 4 and num generated successors 7 (0 ms)
        [GBFS] Search ended.
        [Search] Search time: 0 ms (743179 ns)
        [Search] Number of expanded states: 4
        [Search] Number of generated successors: 7
        [Search] Number of pruned states: 0
        [GBFS] Plan found.
        [GBFS] Plan cost: 3
        [GBFS] Plan length: 3
        (pick ball2 rooma left)
        (move rooma roomb)
        (drop ball2 roomb left)

        ...

        [Repository] Object: count=4, memory=25392 bytes
        [Total] Peak memory usage: 513306624 bytes
        [Total] Total time: 4 ms (4424855 ns)
    """

    def __init__(self) -> None:
        """Register the search patterns and the functions deriving further properties."""
        super().__init__()
        for name, regex, value_type in SEARCH_PATTERNS:
            self.add_pattern(name, regex, "run.log", value_type)

        self.add_function(rename_retained_plan_states)
        self.add_function(parse_repository)
        self.add_function(add_packed_state_bytes)
        self.add_function(process_invalid)
        self.add_function(process_unsolvable)
        self.add_function(add_search_time_s)
        self.add_function(add_idle_time_s)
        self.add_function(add_out_of_memory, "run.err")
        self.add_function(add_out_of_time, "driver.log")
        self.add_function(parse_worker_statistics)
        self.add_function(parse_communication_statistics)
        self.add_function(add_total_time_s)
        self.add_function(add_time_before_search_s)
        self.add_function(add_preprocessing_time_s)
        self.add_function(add_search_time_ms_per_expanded)
        self.add_function(add_memory_mb)
        self.add_function(add_plan_of_result)
        self.add_function(add_coverage)

    @staticmethod
    def get_attributes() -> list[str | Attribute]:
        """Return the report attributes this parser produces."""
        return [
            Attribute("coverage", min_wins=False),
            "out_of_time",
            "out_of_memory",
            "cost",
            "length",
            "unsolvable",
            "invalid",
            "initial_h_value",
            "initial_f_value",
            "num_shared_search_workers",
            "state_ownership",
            "dist_hash_mode",
            "layer_synchronization",
            "num_distributed_search_workers",
            "random_seed",
            "shuffle_successors",
            "instantiate_ground_task",
            "disable_invariant_synthesis",
            "disable_goal_relevance",
            "disable_rule_splitting",
            "disable_positive_normal_form",
            "heuristic_type",
            "heuristic_cost_type",
            "search_cost_type",
            "use_preferred_actions",
            "max_time_s",
            "max_arity",
            "max_num_states",
            "max_num_subsearches",
            "search_status",
            "solution_arity",
            "maximum_effective_width",
            Attribute("average_effective_width", function=arithmetic_mean, digits=2),
            "num_solved_subsearches",
            "num_fluent_variables",
            "static_bits_per_state",
            "fluent_bits_per_state",
            "derived_bits_per_state",
            "numeric_bits_per_state",
            "packed_state_bytes",
            Attribute("time_before_search_s", function=geometric_mean, digits=2),
            Attribute("peak_memory_usage_before_search_bytes", function=geometric_mean),
            Attribute("search_time_s", function=geometric_mean, digits=2),
            Attribute("idle_time_s", function=arithmetic_mean, digits=2),
            Attribute("worker_utilization", function=arithmetic_mean, min_wins=False, digits=3),
            "num_expanded",
            "num_generated_successors",
            "num_deadends",
            "num_pruned",
            "num_generated_candidates",
            "num_transferred_candidates",
            Attribute("communication_overhead", function=arithmetic_mean, digits=3),
            "num_registered_states",
            "num_expanded_until_last_snapshot",
            "num_generated_successors_until_last_snapshot",
            "num_generated_candidates_until_last_snapshot",
            "num_transferred_candidates_until_last_snapshot",
            "num_deadends_until_last_snapshot",
            "num_pruned_until_last_snapshot",
            Attribute("search_time_ms_per_expanded", function=geometric_mean, digits=2),
            Attribute("total_time_s", function=geometric_mean, digits=2),
            Attribute("preprocessing_time_s", function=geometric_mean, digits=2),
            "num_fluent_atoms",
            "num_derived_atoms",
            "num_fluent_fterms",
            "num_objects",
            Attribute("repository_memory_usage_bytes", function=geometric_mean),
            "num_stored_states",
            "num_retained_plan_states",
            "num_queue_pops",
            Attribute("states_memory_usage_bytes", function=geometric_mean),
            Attribute("retained_plan_states_memory_usage_bytes", function=geometric_mean),
            Attribute("search_state_storage_memory_usage_bytes", function=geometric_mean),
            Attribute("search_action_bindings_memory_usage_bytes", function=geometric_mean),
            Attribute("search_predicate_bindings_memory_usage_bytes", function=geometric_mean),
            Attribute("search_axiom_bindings_memory_usage_bytes", function=geometric_mean),
            Attribute("search_function_bindings_memory_usage_bytes", function=geometric_mean),
            Attribute("peak_memory_usage_bytes", function=geometric_mean),
            Attribute("memory_mb", function=geometric_mean),
        ]
