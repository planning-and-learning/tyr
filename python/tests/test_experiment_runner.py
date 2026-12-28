# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

import argparse
from pathlib import Path

import pytest

pytest.importorskip("lab")

from experiments import run_search
from experiments.parser_datalog import DatalogParser
from experiments.parser_lmcut import LMCutParser
from experiments.parser_powerlifted import PowerliftedParser
from experiments.parser_search import SearchParser
from lab import environments


def configuration(**overrides: object) -> dict[str, object]:
    result: dict[str, object] = {
        "name": "lifted",
        "task_kind": "lifted",
        "heuristic": "rpg_ff",
        "seed": 0,
        "args": ["--num-shared-search-workers", "1"],
    }
    result.update(overrides)
    return result


def what(**overrides: object) -> dict[str, object]:
    result: dict[str, object] = {
        "name": "search",
        "planner": "gbfs_lazy",
        "suite_sets": {"local": ["tiny"], "arrhenius": ["ipc"]},
        "configurations": [configuration(), configuration(name="ground", task_kind="ground")],
        "parsers": ["search", "datalog"],
    }
    result.update(overrides)
    return result


def local_how(**overrides: object) -> dict[str, object]:
    result: dict[str, object] = {
        "name": "local",
        "environment": "local",
        "build_dir": "build",
        "output_root": "results",
        "memory_limit_mib": 1024,
        "cpu_time_limit_s": None,
        "wall_time_limit_s": 60,
        "local_processes": 2,
    }
    result.update(overrides)
    return result


def arrhenius_how(**overrides: object) -> dict[str, object]:
    result: dict[str, object] = {
        "name": "cluster",
        "environment": "arrhenius",
        "build_dir": "build",
        "output_root": "results",
        "memory_limit_mib": 16000,
        "cpu_time_limit_s": 60,
        "wall_time_limit_s": 120,
        "account": "project",
        "partition": "cpu",
        "qos": "normal",
        "cpus_per_task": 8,
        "memory_per_cpu_mib": 2000,
        "scheduler_time_limit": "00:02:00",
        "max_tasks": None,
    }
    result.update(overrides)
    return result


def test_validate_what_accepts_valid_config() -> None:
    config = what()
    assert run_search.validate_what(config) is config


@pytest.mark.parametrize(
    ("config", "message"),
    [
        (what(planner="unknown"), "what.planner"),
        (what(configurations=[configuration(task_kind="unknown")]), "task_kind"),
        (what(parsers=["unknown"]), "unknown parsers"),
        (what(planner="powerlifted", configurations=[configuration(task_kind="ground")]), "task_kind 'lifted'"),
    ],
)
def test_validate_what_rejects_invalid_config(config: dict[str, object], message: str) -> None:
    with pytest.raises(run_search.ConfigError, match=message):
        run_search.validate_what(config)


def test_checked_in_presets_are_valid() -> None:
    root = run_search.REPO / "experiments/configs"
    what_paths = sorted((root / "what").rglob("*.json"))
    how_paths = sorted((root / "how").glob("*.json"))

    assert what_paths
    assert how_paths
    for path in what_paths:
        run_search.validate_what(run_search.load_json(path))
    for path in how_paths:
        config = run_search.validate_how(run_search.load_json(path))
        if config["environment"] == "arrhenius":
            assert config["partition"] == "fat", path
            assert config["cpus_per_task"] in {1, 4, 8, 16}, path
            # The planner's limit plus 2 GiB for the launcher.
            assert config["memory_limit_mib"] in {8192, 65536}, path
            assert config["cpus_per_task"] * config["memory_per_cpu_mib"] == config["memory_limit_mib"] + 2048, path


@pytest.mark.parametrize("config", [local_how(), arrhenius_how()])
def test_validate_how_accepts_valid_config(config: dict[str, object]) -> None:
    assert run_search.validate_how(config) is config


@pytest.mark.parametrize(
    ("config", "message"),
    [
        (local_how(local_processes=0), "local_processes"),
        (local_how(partition="cpu"), "Arrhenius keys"),
        (arrhenius_how(account=""), "how.account"),
    ],
)
def test_validate_how_rejects_invalid_config(config: dict[str, object], message: str) -> None:
    with pytest.raises(run_search.ConfigError, match=message):
        run_search.validate_how(config)


def test_cli_how_overrides_take_precedence() -> None:
    config = arrhenius_how()
    args = argparse.Namespace(
        build_dir="build-cli",
        memory_limit_mib=8000,
        cpu_time_limit_s=30,
        no_cpu_time_limit=True,
        max_tasks=4,
        no_max_tasks=True,
    )

    overridden = run_search.apply_how_overrides(config, args)

    assert overridden["build_dir"] == "build-cli"
    assert overridden["memory_limit_mib"] == 8000
    assert overridden["cpu_time_limit_s"] is None
    assert overridden["max_tasks"] is None
    assert config == arrhenius_how()


def test_cli_can_switch_environment() -> None:
    args = argparse.Namespace(
        environment="local",
        local_processes=3,
        no_cpu_time_limit=False,
        no_max_tasks=False,
    )

    overridden = run_search.apply_how_overrides(arrhenius_how(), args)

    assert run_search.validate_how(overridden) is overridden
    assert overridden["environment"] == "local"
    assert overridden["local_processes"] == 3
    assert "account" not in overridden


def test_suite_and_configuration_selection() -> None:
    ground = configuration(name="ground", task_kind="ground")
    config = what(configurations=[configuration(), ground])
    assert run_search.select_suites(config, local_how(), None) == ["tiny"]
    assert run_search.select_suites(config, arrhenius_how(), None) == ["ipc"]
    assert run_search.select_suites(config, local_how(), ["custom"]) == ["custom"]
    assert run_search.select_configurations(config, ["ground"]) == [ground]
    with pytest.raises(run_search.ConfigError, match="unknown configurations: missing"):
        run_search.select_configurations(config, ["missing"])


def test_default_output_separates_planners() -> None:
    how_config = local_how(output_root="experiments/data")
    astar = what(name="ipc", planner="astar_eager")
    gbfs = what(name="ipc", planner="gbfs_lazy")

    assert run_search.default_output_dir(astar, how_config) != run_search.default_output_dir(gbfs, how_config)


def test_search_parser_reads_the_inputs_the_widths_and_the_state_layout(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """[INPUT] Instantiate ground task: 1
[INPUT] Max time in seconds: none
[INPUT] Disable positive normal form: 1
[INPUT] Heuristic type: rpg_ff
[INPUT] Max arity: 2
[Task] Number of fluent variables: 11
[Task] Static bits per state: 24
[Task] Fluent bits per state: 33
[Task] Derived bits per state: 1
[Task] Numeric bits per state: 128
[SIW] Maximum effective width: 2
[SIW] Average effective width: 1.5
[SIW] Number of solved subsearches: 8
SearchResult(status=SOLVED, plan_length=31, plan_cost=31)
""",
        encoding="utf-8",
    )
    props: dict[str, object] = {}

    SearchParser().parse(tmp_path, props)

    assert props["instantiate_ground_task"] == 1
    assert "max_time_s" not in props
    assert props["disable_positive_normal_form"] == 1
    assert props["heuristic_type"] == "rpg_ff"
    assert props["max_arity"] == 2
    assert props["num_fluent_variables"] == 11
    assert props["static_bits_per_state"] == 24
    assert props["packed_state_bytes"] == 4 * (2 + 1) + 16
    assert props["maximum_effective_width"] == 2
    assert props["average_effective_width"] == 1.5
    assert props["num_solved_subsearches"] == 8
    assert props["search_status"] == "SOLVED"
    assert props["length"] == 31
    assert props["cost"] == 31
    assert props["coverage"] == 1


def test_search_parser_reads_the_states_memory_of_one_worker(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        "[INPUT] Num shared search workers: 1\n[StateRepository] StateGround: count=7, memory=300 bytes\n",
        encoding="utf-8",
    )
    props: dict[str, object] = {}

    SearchParser().parse(tmp_path, props)

    assert props["states_memory_usage_bytes"] == 300
    assert "retained_plan_states_memory_usage_bytes" not in props


def test_datalog_parser_reads_each_component_s_summary(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """[Successor generator] Summary
[ProgramStatistics] N_exec =         69    | executions
[ProgramStatistics] T_avg  = 10.77536231884058 us | average time
[AggregatedRuleStatistics] T_avg      = 1.3074534161490683 us | average time
[AggregatedRuleStatistics] T_avg_min  =          1 us | minimum average time
[AggregatedRuleStatistics] T_avg_max  =         86 us | maximum average time
[AggregatedRuleStatistics] T_avg_med  =         30 us | median average time
[Axiom evaluator] No statistics
[RPGHeuristic] Summary
[ProgramStatistics] N_exec =          7    | executions
[ProgramStatistics] T_avg  =          0 us | average time
""",
        encoding="utf-8",
    )
    props: dict[str, object] = {}

    DatalogParser().parse(tmp_path, props)

    assert props["succgen_prog_n_exec"] == 69
    assert props["succgen_prog_t_avg_us"] == pytest.approx(10.77536231884058)
    assert props["succgen_rule_t_avg_us"] == pytest.approx(1.3074534161490683)
    assert [props[f"succgen_rule_t_avg_{name}_us"] for name in ("min", "max", "med")] == [1, 86, 30]
    assert "axiom_prog_n_exec" not in props
    assert props["ff_prog_n_exec"] == 7
    assert props["ff_prog_t_avg_us"] == 0


def test_search_parser_reads_parallel_statistics(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """[INPUT] Num shared search workers: 2
[INPUT] State ownership: shared
[INPUT] Distribution hash mode: random
[INPUT] Layer synchronization: barrier
[Task] Peak memory usage before search: 2000 bytes
[Task] Time before search: 20 ms (20000000 ns)
[GBFS] Start node h_value: 3.5
[GBFS] Plan cost: 1.25e+1
[GBFS] Plan length: 3
[Search] Search time: 100 ms (100000000 ns)
[Search] Idle worker time: 75 ms (75000000 ns)
[Search] Worker utilization: 0.8125
[Search] Number of expanded states: 40
[Search] Number of generated successors: 70
[Search] Number of dead-end states: 2
[Search] Number of pruned states: 5
[Search] Number of generated candidates: 100
[Search] Number of transferred candidates: 40
[Search] Communication overhead: 0.4
[Search] Number of registered states: 65
[Search] State storage memory usage: 1000 bytes
[Search] Action bindings memory usage: 101 bytes
[Search] Predicate bindings memory usage: 102 bytes
[Search] Axiom bindings memory usage: 103 bytes
[Search] Function bindings memory usage: 104 bytes
[Search] Worker 0: idle=25000000 ns, expanded=25, generated=40, deadends=1, pruned=2, registered=35, \
state_storage=600 bytes
[Search] Worker 1: idle=50000000 ns, expanded=15, generated=30, deadends=1, pruned=3, registered=30, \
state_storage=400 bytes
[Search] Worker 0 communication: generated_candidates=60, transferred_candidates=10
[Search] Worker 1 communication: generated_candidates=40, transferred_candidates=30
[Search] Number of expanded states at last snapshot: 39
[Search] Number of generated successors at last snapshot: 69
[Search] Number of generated candidates at last snapshot: 99
[Search] Number of transferred candidates at last snapshot: 39
[Search] Number of deadend states at last snapshot: 1
[Search] Number of pruned states at last snapshot: 4
[Repository] Object: count=12, memory=25552 bytes
[Repository] AtomGroundFluent: count=36, memory=18944 bytes
[StateRepository] StateLifted: count=4, memory=200 bytes
[Total] Peak memory usage: 3000 bytes
[Total] Total time: 120 ms (120000000 ns)
""",
        encoding="utf-8",
    )
    props: dict[str, object] = {}

    SearchParser().parse(tmp_path, props)

    assert props["cost"] == 12.5
    assert props["initial_h_value"] == 3.5
    assert props["num_shared_search_workers"] == 2
    assert props["state_ownership"] == "shared"
    assert props["dist_hash_mode"] == "random"
    assert props["layer_synchronization"] == "barrier"
    assert props["idle_time_ns"] == 75_000_000
    assert props["idle_time_s"] == 0.075
    assert props["worker_utilization"] == 0.8125
    assert props["num_generated_successors"] == 70
    assert props["num_deadends"] == 2
    assert props["num_pruned"] == 5
    assert props["num_generated_candidates"] == 100
    assert props["num_transferred_candidates"] == 40
    assert props["communication_overhead"] == 0.4
    assert props["num_registered_states"] == 65
    assert props["search_state_storage_memory_usage_bytes"] == 1000
    assert props["search_function_bindings_memory_usage_bytes"] == 104
    assert props["num_objects"] == 12
    assert props["repository_num_records_by_type"] == {"Object": 12, "AtomGroundFluent": 36}
    assert props["repository_memory_usage_bytes"] == 44496
    assert props["num_retained_plan_states"] == 4
    assert props["peak_memory_usage_before_search_bytes"] == 2000
    assert props["time_before_search_ns"] == 20_000_000
    assert props["peak_memory_usage_bytes"] == 3000
    assert props["num_fluent_atoms"] == 36
    assert props["num_derived_atoms"] == 0
    assert props["worker_idle_time_ns"] == [25_000_000, 50_000_000]
    assert props["worker_num_expanded"] == [25, 15]
    assert props["worker_num_generated_successors"] == [40, 30]
    assert props["worker_num_registered_states"] == [35, 30]
    assert props["worker_state_storage_memory_usage_bytes"] == [600, 400]
    assert props["worker_utilizations"] == [0.75, 0.5]
    assert props["worker_num_generated_candidates"] == [60, 40]
    assert props["worker_num_transferred_candidates"] == [10, 30]
    assert props["worker_communication_overheads"] == pytest.approx([1 / 6, 0.75])
    assert props["num_generated_successors_until_last_snapshot"] == 69
    assert props["num_generated_candidates_until_last_snapshot"] == 99
    assert props["num_transferred_candidates_until_last_snapshot"] == 39
    assert props["num_deadends_until_last_snapshot"] == 1
    assert props["num_pruned_until_last_snapshot"] == 4
    assert props["retained_plan_states_memory_usage_bytes"] == 200
    assert "states_memory_usage_bytes" not in props


def test_search_parser_rejects_incomplete_worker_statistics(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """[INPUT] Num shared search workers: 2
[Search] Worker 0: idle=0 ns, expanded=1, generated=2, deadends=0, pruned=0, registered=2, state_storage=100 bytes
""",
        encoding="utf-8",
    )
    props: dict[str, object] = {}

    SearchParser().parse(tmp_path, props)

    assert props["unexplained_errors"] == ["Unexpected search worker indices: [0]"]


def test_search_parser_rejects_missing_worker_statistics(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """[INPUT] Num shared search workers: 2
[Search] Number of expanded states: 1
""",
        encoding="utf-8",
    )
    props: dict[str, object] = {}

    SearchParser().parse(tmp_path, props)

    assert props["unexplained_errors"] == ["Unexpected search worker indices: []"]


def test_search_parser_rejects_mismatched_communication_statistics(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """[INPUT] Num shared search workers: 2
[Search] Number of generated candidates: 10
[Search] Number of transferred candidates: 4
[Search] Communication overhead: 0.4
[Search] Worker 0 communication: generated_candidates=5, transferred_candidates=1
[Search] Worker 1 communication: generated_candidates=4, transferred_candidates=3
""",
        encoding="utf-8",
    )
    props: dict[str, object] = {}

    SearchParser().parse(tmp_path, props)

    assert props["unexplained_errors"] == [
        "Communication aggregate does not match worker values: num_generated_candidates"
    ]


def test_search_parser_rejects_missing_communication_worker_statistics(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """[INPUT] Num shared search workers: 2
[Search] Number of generated candidates: 10
[Search] Number of transferred candidates: 4
[Search] Worker 0: idle=0 ns, expanded=1, generated=2, deadends=0, pruned=0, registered=2, state_storage=100 bytes
[Search] Worker 1: idle=0 ns, expanded=1, generated=2, deadends=0, pruned=0, registered=2, state_storage=100 bytes
""",
        encoding="utf-8",
    )
    props: dict[str, object] = {}

    SearchParser().parse(tmp_path, props)

    assert props["unexplained_errors"] == ["Missing communication worker statistics"]


def test_search_parser_derives_zero_communication_overhead(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """[INPUT] Num shared search workers: 2
[Search] Worker 0 communication: generated_candidates=0, transferred_candidates=0
[Search] Worker 1 communication: generated_candidates=0, transferred_candidates=0
""",
        encoding="utf-8",
    )
    props: dict[str, object] = {}

    SearchParser().parse(tmp_path, props)

    assert props["num_generated_candidates"] == 0
    assert props["num_transferred_candidates"] == 0
    assert props["communication_overhead"] == 0
    assert props["worker_communication_overheads"] == [0, 0]


def test_arrhenius_state_round_trip(tmp_path: Path) -> None:
    lifted = configuration()
    what_config = what(configurations=[lifted, configuration(name="ground", task_kind="ground")])
    how_config = arrhenius_how()
    configurations = [lifted]
    encoded = run_search.encode_state(what_config, how_config, ["ipc"], configurations, tmp_path / "experiment")

    restored = run_search.decode_state(encoded)

    assert restored[:4] == (what_config, how_config, ["ipc"], configurations)
    assert restored[4] == (tmp_path / "experiment").resolve()
    environment = run_search.make_environment(how_config, encoded)
    assert isinstance(environment, environments.ArrheniusEnvironment)
    assert f"{run_search.STATE_ENV}={encoded}" in environment.export


@pytest.mark.parametrize("wall_time_limit_s", [300, 600])
@pytest.mark.parametrize(
    ("cpus_per_task", "memory_per_cpu_mib"),
    [(1, 67584), (4, 16896), (8, 8448), (16, 4224)],
)
def test_arrhenius_slurm_submission(
    tmp_path: Path, monkeypatch: pytest.MonkeyPatch, wall_time_limit_s: int, cpus_per_task: int, memory_per_cpu_mib: int
) -> None:
    presets = run_search.REPO / "experiments/configs"
    what_config = run_search.validate_what(
        run_search.load_json(presets / f"what/gbfs_lazy/2026-8-7-gbfs_lazy-lifted-parallel-search-{cpus_per_task}.json")
    )
    how_config = run_search.apply_how_overrides(
        run_search.load_json(presets / f"how/arrhenius-build-65536m-{wall_time_limit_s}s-{cpus_per_task}cpu.json"),
        argparse.Namespace(no_max_tasks=True),
    )
    suites = run_search.select_suites(what_config, how_config, None)
    output_dir = tmp_path / "experiment"
    encoded = run_search.encode_state(what_config, how_config, suites, what_config["configurations"], output_dir)
    environment = run_search.make_environment(how_config, encoded)
    experiment = run_search.Experiment(path=output_dir, environment=environment)
    for _ in range(1001):
        experiment.add_run()
    experiment.add_step("start", experiment.start_runs)
    submissions: list[list[str]] = []

    def submit(command: list[str], **_kwargs: object) -> bytes:
        submissions.append(command)
        return b"Submitted batch job 123\n"

    monkeypatch.setattr(environments.subprocess, "check_output", submit)

    environment.run_steps(experiment.steps)

    assert len(submissions) == 1
    command = submissions[0]
    assert command[:2] == ["sbatch", "--export"]
    exported = command[2].split(",")
    assert "PATH" in exported
    state = next(value for value in exported if value.startswith(f"{run_search.STATE_ENV}="))
    restored = run_search.decode_state(state.split("=", 1)[1])
    assert restored[1]["wall_time_limit_s"] == wall_time_limit_s
    assert restored[1]["memory_limit_mib"] == 65536
    assert restored[1]["cpus_per_task"] * restored[1]["memory_per_cpu_mib"] == 67584
    assert restored[2] == ["htg"]
    assert restored[0] == what_config
    assert restored[3] == what_config["configurations"]
    assert len(restored[3]) == 2
    for config, mode, name in zip(
        restored[3],
        ["shared", "distributed"],
        ["shared", "hash-random"],
        strict=True,
    ):
        assert config["name"] == f"gbfs-lazy-lifted-hff-pref-{name}-{cpus_per_task}"
        expected_args = [
            "-H",
            "rpg_ff",
            "-R",
            "0",
            "--heuristic-cost-type",
            "unit",
            "--num-shared-search-workers",
            str(restored[1]["cpus_per_task"]),
            "--state-ownership",
            mode,
            "--dist-hash-mode",
            "random",
        ]
        assert run_search.planner_command("gbfs_lazy", config)[11:] == expected_args

    script = Path(command[-1]).read_text(encoding="utf-8")
    assert "#SBATCH --partition=fat\n" in script
    assert "#SBATCH --account=naiss2026-4-697-cpu\n" in script
    assert "#SBATCH --qos=normal\n" in script
    assert "#SBATCH --time=24:00:00\n" in script
    assert f"#SBATCH --cpus-per-task={cpus_per_task}\n" in script
    assert f"#SBATCH --mem-per-cpu={memory_per_cpu_mib}M\n" in script
    assert "#SBATCH --array=1-501\n" in script
    assert "RUNS_PER_TASK=2\n" in script


@pytest.mark.parametrize(
    ("config", "expected"),
    [
        (configuration(), ["-H", "rpg_ff", "-R", "0", "--num-shared-search-workers", "1"]),
        (
            configuration(task_kind="ground", heuristic="blind", seed=7, args=["--num-shared-search-workers", "8"]),
            ["-H", "blind", "-R", "7", "-G", "--num-shared-search-workers", "8"],
        ),
        (
            configuration(args=["--num-shared-search-workers", "4", "-S", "--heuristic-cost-type", "unit"]),
            ["-H", "rpg_ff", "-R", "0", "--num-shared-search-workers", "4", "-S", "--heuristic-cost-type", "unit"],
        ),
    ],
)
def test_planner_command(config: dict[str, object], expected: list[str]) -> None:
    assert run_search.planner_command("gbfs_lazy", config) == [
        "{run_planner}",
        "{domain}",
        "{problem}",
        "plan.out",
        "{planner_exe}",
        "-D",
        "{domain}",
        "-P",
        "{problem}",
        "-O",
        "plan.out",
        *expected,
    ]


def test_powerlifted_command() -> None:
    config = configuration(heuristic="landmark", seed=1, args=["-s", "astar", "--supporter", "hmax"])
    assert run_search.planner_command("powerlifted", config) == [
        "{run_planner}",
        "{domain}",
        "{problem}",
        "sas_plan",
        "{planner_exe}",
        "-d",
        "{domain}",
        "-i",
        "{problem}",
        "-e",
        "landmark",
        "--seed",
        "1",
        "-s",
        "astar",
        "--supporter",
        "hmax",
    ]


def test_lmcut_parser_derives_time_shares(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """[LMCut] Number of evaluations: 4
[LMCut] Number of hmax runs: 10
[LMCut] Hmax time: 6 ms (6000000 ns)
[LMCut] Goal zone time: 0 ms (500000 ns)
[LMCut] Before goal zone time: 3 ms (3000000 ns)
[LMCut] Cut time: 0 ms (500000 ns)
""",
        encoding="utf-8",
    )
    LMCutParser().parse(tmp_path, props := {})

    assert props["lmcut_hmax_runs_per_evaluation"] == pytest.approx(2.5)
    assert props["lmcut_time_ms_per_evaluation"] == pytest.approx(2.5)
    assert props["lmcut_hmax_time_share"] == pytest.approx(0.6)
    assert props["lmcut_before_goal_zone_time_share"] == pytest.approx(0.3)


def test_powerlifted_parser_reads_search_statistics(tmp_path: Path) -> None:
    (tmp_path / "run.log").write_text(
        """Initial heuristic value 10
Goal found at: 0.000372
Total time: 0.000376
Total plan cost: 10
Plan length: 2 step(s).
Expanded 3 state(s).
Generated 7 state(s).
Peak memory usage: 8040 kB
""",
        encoding="utf-8",
    )
    (tmp_path / "run.err").write_text("", encoding="utf-8")
    (tmp_path / "driver.log").write_text("", encoding="utf-8")
    PowerliftedParser().parse(tmp_path, props := {})

    assert props["coverage"] == 1
    assert props["cost"] == 10
    assert props["length"] == 2
    assert props["num_expanded"] == 3
    assert props["search_time_s"] == pytest.approx(0.000376)
    assert props["memory_mb"] == pytest.approx(8.04)
    assert props["out_of_time"] == 0
