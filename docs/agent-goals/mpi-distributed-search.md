# MPI distributed search

## Goal

Run tyr's parallel deterministic search (A* first; GBFS and BrFS after) across processes with MPI, as distributed HDA*
in "Parallel Search Goes Lifted: K-Parallel and Hash-Distributed A*" (paper repository:
`/home/dominik/projects/papers/Distributed-Parallel-Datalog-Paper`). The threaded search and the MPI search run the
same library code; they differ only in the transport.

## Starting point

Parallel search already delivers successors as messages (the pending-delivery protocol):

- The sender registers a successor at its owner, reports `on_generate_transition(source, label, successor)`, and
  queues a delivery: state, g, accumulators, policy metadata (the parent as `(worker, state index)`), goal flag and the
  generator's `StateDelta`. A delivery holds a work credit until its owner accepts it.
- The owner drains its deliveries before expanding and runs the ordinary `accept_successor`; it alone touches its
  search nodes and reports `on_accept_successor(successor, outcome)`.
- Pruning reads only what the owner has: `should_prune_successor_state(succ_state, delta, parent_is_start, is_new)`.
- The priority-layer barrier counts undelivered deliveries as work.

## Decisions

- No shared memory is assumed. Each rank parses the task, grounds it and builds its own repositories, successor
  generator, axiom evaluator, heuristic and strategies; ranks share only messages.
- MPI lives in the executables. They own `MPI_Init`/finalize, rank and size, and implement the library's
  communicator with Boost.MPI from `pyurd-native` (`.venv/lib/python3.11/site-packages/pyurd_native`). `libtyr_core`
  and pytyr do not link MPI.
- The library talks to other workers only through a communicator interface: send a message to a rank, poll received
  messages, all-reduce a minimum, broadcast, and the termination token. The threaded search uses an in-process
  communicator of the same interface.
- The library never reaches into another worker (no `engine.worker(owner)` on another rank, no reads of other open
  lists or search spaces): delivery is a send, the layer decision a reduction, plan reconstruction a parent request
  passed rank to rank, statistics a reduction.
- Termination and layer advance follow the paper: Safra termination detection, then an all-reduce of the next
  f-value.
- One search worker per rank at first.

## Non-goals (first slices)

- Lifted tasks (their atom and variable numbering differs per process; they need semantic keys, the paper's LZH).
- Pruning strategies in distributed mode (IW needs the delta, which is index-based): rejected at validation.
- Threads within a rank.

## Tasks

- [ ] Communicator interface in the library and an in-process implementation; the threaded parallel policy sends
      deliveries through it instead of pushing into the owner's queue directly. Behavior and tests unchanged.
- [ ] Remove the remaining cross-worker reads from the parallel policy: the barrier reduces each worker's minimum
      priority, open count and pending count through the communicator; the incumbent cost, goal, timeout, exceptions and
      best-h updates go through it.
- [ ] Safra termination detection plus all-reduce layer advance, replacing the shared work credits and the mutex
      barrier; the in-process communicator runs it in the unit tests.
- [ ] Distributed plan reconstruction: the goal's owner traces its parents through requests to each parent's owner,
      and the plan is assembled on rank 0.
- [ ] Delivery encoding for ground tasks: a delivery carries the state's facts (FDR indices) and numeric values
      instead of an index into the owner's repository; the owner registers the decoded state. The threaded policy uses
      the same encoding.
- [ ] Ground-task agreement check: after grounding, each rank hashes its FDR variables and atoms; an all-reduce
      compares them and the search refuses to start on a mismatch.
- [ ] Statistics: per-rank statistics reduced to rank 0, matching the threaded search's aggregation.
- [ ] MPI communicator in the executables (Boost.MPI, non-blocking sends batched per destination), the CLI option to
      choose it, and launching with `mpiexec`; only rank 0 prints the result.
- [ ] Ground A* with MPI on the paper's hard ground tasks: same plan costs as the threaded search, and a comparison
      with the paper's distributed HDA* times.
- [ ] Lifted slice: semantic keys for the state encoding, the delta and the owner hash (LZH).
- [ ] GBFS and BrFS with MPI.

## Validation

- `cmake --build build --target core -j20`; the planning search tests (`planning_search_engine`,
  `planning_plan_reconstruction`, the `planning_algorithms_*_statistics` suites) pass unchanged after each task.
- The in-process communicator runs every distributed-mode test inside the unit tests, without MPI.
- MPI runs: `mpiexec -n <ranks>` on the executables, plan costs equal to the sequential search's.
- Benchmarks against the threaded search on the logistics and organic-synthesis tasks used for the pending-delivery
  work (12 workers), and against the paper's distributed HDA* results.
