# Unextended and extended states

Implemented in tyr; runir and the planners are open (below). It details "When they run" of `ground-search-performance.md`.

## Goal

A state's derived atoms follow from its facts and numeric values, yet every state was stored with them, so the axioms ran
for every new state: 13 to 61 per expanded state in the four domains measured. Lazy greedy search reads them only when it
expands a state.

Two types say which states have derived atoms, so that the compiler checks it:

| | `UnextendedState` | `ExtendedState` |
|---|---|---|
| Content | fluent facts, numeric values, timeline | an unextended state and its derived atoms |
| Stored | yes: it is what identifies a state | never: a builder only, as a node is |
| Made by | generating a successor, reading the repository | `AxiomEvaluator::extend` |

## Who takes which

| Unextended | Extended |
|---|---|
| state repository, plans, search spaces | successor generation from a node |
| duplicate detection, `StateDelta`, novelty | heuristics |
| metric (it reads numeric values only) | goals and conditions over derived atoms |
| parallel search's messages and state routing | over-all conditions of a temporal task |
| | `AtomDelta`, formatting a state with its derived atoms |

`StateContext`, what conditions and expressions are evaluated in, splits the same way: evaluating a derived literal takes an
`ExtendedStateContext`, everything else either.

## Decisions

- **Extending does not copy.** An extended state shares the unextended one and owns a pooled builder of derived atoms.
- **Derived atoms are not kept.** Who needs them again extends again. No map from states to derived atoms: that would be a
  cache.
- **A node is extended like its state.** `ExtendedNode` is an `UnextendedNode` and its state extended, also never stored:
  `AxiomEvaluator::extend` makes either.
- **Successor generation gets the extended node** from its caller: the generator has no axiom evaluator. `Environment` has
  all three services: it takes an extended node, or extends the one it is given.
- **Goals.** A goal without derived atoms is tested on the unextended state when it is generated. One with derived atoms is
  tested by lazy greedy search when it expands the state, before the heuristic; by the others when they generate it. A* and
  its heuristic share that one extension. A goal strategy says whether it reads derived atoms; the default is yes.
- **Temporal tasks** extend on generation too: a state whose over-all conditions fail is never registered, and these may
  read derived atoms.
- **Parallel search** tests goals at the worker that owns the state, not at the one that generated it: once per new state
  instead of once per generated one.

## Result

LTO and PGO, one thread, ground, against tyr `39a7d63e`.

Lazy greedy search with hFF and preferred operators:

| | Expanded states per second | |
|---|---|---|
| optical-telegraphs | 378 to 1848 | 4.9x |
| psr-large | 1701 to 7084 | 4.2x |
| openstacks | 102 to 345 | 3.4x |
| philosophers | 4114 to 10046 | 2.4x |

- 3.6x in the geometric mean (medians of 3 runs of 8 s). Tasks without axioms keep their speed; 13 smaller tasks,
  philosophers and miconic-fulladl among them, keep their expansions and plans.
- Up to 12 tasks each of 8 domains with axioms, 20 s of search: 68 of 96 solved instead of 66. Expansions of the tasks solved
  by both stay the same in 7 domains and grow by 12% in miconic-fulladl.
- Testing goals later can cost more on small tasks: psr-middle's test task needs up to 5 times the expansions (54 to 284 with
  the blind heuristic).

Eager A*, which gains nothing and extends each expanded state once more:

| | blind | hmax |
|---|---|---|
| openstacks | 0.98x | 0.99x |
| optical-telegraphs | 1.00x | 1.00x |
| philosophers | 0.89x | 0.98x |
| psr-large | 1.06x | 1.02x |

One run of 8 s each.

## Open

- [x] Breadth-first search extends on generation only for a goal with derived atoms, and keeps doing so. Leaving it to the
  expansion was measured (ground, instructions of the whole run, geometric means): philosophers 0.78x (4 tasks) and
  optical-telegraphs 0.67x (1), but psr-middle 1.32x (14) and psr-large 1.42x (6), up to 2.4x, for the extra expansions in
  the last layer. IW and SIW have to keep it: they test a state for the goal before they prune it, and a pruned state is
  never expanded.
- [x] A timed effect's over-all part reads derived atoms: it is checked in the state a transition leaves, which is extended,
  instead of in the successor. A state may therefore hold an enabled effect whose over-all part fails in it, until it is left.
- [ ] The lifted heuristics leave out derived atoms and negated conditions (no positive normal form): 0 in every state where
  the goal has only derived atoms.
- [ ] runir evaluates features on derived atoms, also of program states it has stored: it has to extend those when it reads
  them. Its state graphs and its graph explorer show derived atoms and need an evaluator too.
- [ ] Planners built on tyr extend a state before they evaluate a heuristic or a goal on it.
