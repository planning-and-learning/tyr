# Ground search: where Fast Downward is still faster

A running list. Update it with every measurement; mark items as tried (with the result) instead of deleting them.

## Setup

- 2026-12-29, tyr `005b9031` plus rule indices in the ground scheduler, LTO and PGO, against Fast Downward's release build.
- Lazy greedy search with hFF and preferred operators: `gbfs_lazy -H rpg_ff -G` and
  `let(h,ff(),lazy_greedy([h],preferred=[h]))`. Up to 3 tasks per IPC domain (at 50, 75 and 95% of its list), 5 s of
  search, one run each. Counted: tasks both searched for at least 0.5 s (69 domains).
- Measure: evaluated states per second. Both evaluate a state when it leaves the queue. The searches visit different states.

## Result

tyr is faster in 12 domains (caldera 3.4x, scanalyzer 2.2-2.4x), Fast Downward 2.3x faster in the geometric mean. In the
domains with the largest gaps, hFF is mostly not the cause:

| tyr's time goes to | Domains | Share | tyr / Fast Downward |
|---|---|---|---|
| Axioms | optical-telegraphs, openstacks, philosophers, psr-large | 71-84% | 0.02, 0.02, 0.05, 0.07 |
| Successors | childsnack, citycar, logistics98 | 56-95% | 0.06, 0.10, 0.13 |
| hFF | hiking (agl14), rovers | 67%, 63% | 0.08, 0.15 |
| hFF, extracting the relaxed plan | visitall (sat14) | 93%, 49% of it extraction | 0.19 |

## 1. Axioms

They run for every new successor when it is generated (`register_successor_state`), Fast Downward's when the state leaves
the queue. Per axiom evaluation tyr is not slow; it runs far more of them:

| | New states per expanded state | tyr: new states/s, axioms included | Fast Downward: evaluated states/s |
|---|---|---|---|
| philosophers | 13 | 33 000 | 37 900 |
| optical-telegraphs | 52 | 8 700 | 7 300 |
| openstacks | 61 | 2 500 | 2 600 |
| psr-large | 29 | 36 400 | 12 800 |

- [x] **When they run.** Tried and removed (`41c69525` to `a60409c6`): a stored state had no derived atoms, and lazy greedy
  search extended a state by them when it expanded it.
  - Expanded states per second (median of 3 runs of 8 s): optical-telegraphs 378 to 1848, psr-large 1701 to 7084,
    openstacks 102 to 345, philosophers 4114 to 10046; 3.6x in the geometric mean. Tasks without axioms were unchanged.
  - Coverage hardly gained: up to 12 tasks each of 8 domains with axioms, 20 s of search, 68 of 96 solved instead of 66.
    Eager A* and breadth-first search gained nothing.
  - Cost: two types each for states and nodes, through every interface, and goals over derived atoms tested later.
- [x] **What one evaluation costs**, as a share of the axioms' time before the change:

| | philosophers | optical-telegraphs | openstacks | psr-large |
|---|---|---|---|---|
| Negative conditions (`Scheduler::begin_stratum`) | 25 | 31 | 63 | 0 |
| Derived atoms into the state (`read_derived_atoms_from_fact_set`) | 23 | 28 | 2 | 30 |
| State's facts into the program (`insert_unextended_state`) | 25 | 17 | 1 | 10 |
| Reset | 12 | 16 | 30 | 36 |

  - Done: the scheduler lists the negative literals once per stratum, as rule index and fact; a ground task's derived atoms
    are found by their row in a table instead of being interned again (a lifted program's rows are new in every evaluation).
  - Result, expanded states per second: optical-telegraphs 158 to 349, openstacks 38 to 79, philosophers 2442 to 3761,
    psr-large 1056 to 1606. Lifted and tasks without axioms are unchanged.
  - Left: loading the state's facts and the reset, which is linear in the axioms.

## 2. Successors

All successors of a state are built and stored when it is expanded; Fast Downward builds one when it leaves the queue.

- [x] **Deferring them.** Tried and removed twice. The second time the queue held the parent state and the transition, as a
  full transition builder (over 500 bytes each in childsnack; an interned binding was not measured). Against `a60409c6`,
  lazy greedy search with hFF, 5 s a task, 24 runs at once (so single tasks are noisy):

| | Expanded states/s | Memory | Expansions (both solved) | Plan cost | Solved |
|---|---|---|---|---|---|
| Ground, IPC (265 tasks) | 1.20x | 1.41x | 1.23x | 1.06x | 120 instead of 121 |
| Lifted, hard to ground (44 tasks) | 1.27x | 1.66x | 1.13x | 1.02x | 21 and 21 |

- [x] **Skipping the lookup before storing**, in tasks without axioms or time, where storing finds a known state itself. Tried
  and removed: 0.99x the instructions per new state in ground, 1.00x in lifted (12 domains, one task each).
- [x] **Single-threaded state storage** (`urd::single_threaded` in all pools, state records and timelines), measured, not
  added. Cycles per new state: ground 0.96x with hFF, 0.92x blind; lifted 1.00x and 0.98x (8 domains, median of 3 runs of 4 s,
  busy machine). The repository would need the thread safety in its type, and with it every view of a state.
- [ ] What building one costs. Shares of all time in childsnack, citycar and logistics98: storing the state 10-38%, looking
  it up before 7-29%, writing its effects 10-21%. Across these: hashing 15-30%, growing hash tables 10-22%, locks 9-20%.

## 3. Extracting the relaxed plan

Half of the time in visitall, whose relaxed plans are long (1023 and 3135 actions in the start states measured, against
68-188 in parking, transport and elevators).

- [x] **From a rule to its actions' rows**, 37% of the extraction: a hash lookup, the actions, then each action's row.
  - Done: a ground program maps each rule to the rows of its actions, by rule index.
  - Result, expanded states per second: visitall-sat14 752 to 967, visitall-sat11 2459 to 3135. Ground LM-cut, which reads
    the same mapping: about 10% fewer instructions per state over 11 tasks; lifted is unchanged.
- [ ] Left in visitall-sat14, as a share of the extraction: finding the preconditions (34%), reading an action's cost (26%),
  adding the action to the plan's set (26%).

## Lazy greedy search with hFF and landmarks (2026-12-30)

356 IPC tasks, ground, 21 s, 8 GB, 28 at once on a shared machine; unit costs, preferred actions. Plans validated.

| Change | Solved | Effect |
|---|---|---|
| Before | 245 | |
| Cost buckets as sequences (undone: sets hold no duplicates and no stale heads) | 246 | x1.13 expanded states/s (geometric mean, 85 unsolved tasks), measured with the next point |
| Landmark fixpoint: later achievers filter the result in place | 249 | caldera p13 solved; the fixpoint up to 3x faster |
| Delete rules only for atoms with a complement | 249 | tasks with over 1 s for landmarks and first h values: 45 to 29; solved in 10 s: 226 to 232 |

- Tried and dropped: actions instead of successors in the queue. It has to intern every applicable action in lifted, takes more
  memory than generating the successors of a parent on demand, and the median speed stays the same.
- Taken back: the rules that wait on a fact in one array (never measured alone; the numbers above from 246 on include it).
- Taken back unmeasured: remembering which goals hold, so that the check for all goals does not start over after each cost.
- Which of several equally cheap achievers is the witness matters a lot, but no order is right everywhere. It decides which
  applicable actions are preferred. Kept in program order: another order is as arbitrary.

  | Order of the ready rules | Solved | Parking (of 8) | States in blocks p10-0 |
  |---|---|---|---|
  | Program order (kept) | 248-249 | 1 or fewer | 165 |
  | Last first | 252-253 | 8 | 22470 |
  | Facts last first, their rules in order (closest to Fast Downward) | 243 | 0 | 165 |
  | The same, but the rules applicable in the state last first | 256 | 8 | 22470 |
  | All applicable actions that reach a needed fact at its cost are preferred (FF's helpful actions) | 237-241 | 8 | about 470 |

  Without parking, last first gains nothing. Three runs of it differ in one task.
- Tried and dropped: disjunctive landmarks (at most 4 facts of one predicate, as in LAMA): 253 instead of 252. Fast Downward
  gains 6 tasks by them (251 instead of 245).
- Tried and dropped: looking up a true fact's cost once instead of for each rule that waits on it when hFF is reset. No
  measurable effect (85 tasks).
- Where the time goes in unsolved tasks, one per domain (49), first 12 s, mean share: hFF 59% (Datalog run 34%, reset 15-18%,
  extraction 4%, axioms 3%), storing states 16%, successors 7%, landmarks 4%, invariants 4%.
- 18 of 97 unsolved tasks need over 5 s before the search starts. Fast Downward solves two of these: openstacks-strips p10 and
  p20, in 8-9 s, where the invariant synthesis takes most of our 36 and 45 s.
- Not worth it: dropping dominated unary operators, as Fast Downward does. The median domain loses 0.4% of them.
- Done: the landmarks and hFF can share one relaxed program (`RPGProgram`).
