Supported PDDL
==============

tyr reads PDDL through `loki <https://github.com/drexlerd/Loki>`__, which parses it, normalizes it and hands tyr the
normalized task (Helmert 2009, Section 4): typing and ``either`` types become static predicates, equality is
materialized, disjunctions are split into several actions, existential quantifiers become parameters and universal
quantifiers are expanded. Every requirement loki parses is supported; the search algorithms reject the tasks they are
not written for (``ValueError``), the environments none.

Requirements
------------

.. list-table::
   :header-rows: 1
   :widths: 34 66

   * - Requirement
     - Support
   * - ``:strips``, ``:typing``, ``:negative-preconditions``, ``:equality``
     - Supported.
   * - ``:disjunctive-preconditions``, ``:existential-preconditions``, ``:universal-preconditions``,
       ``:quantified-preconditions``, ``:adl``
     - Supported, through loki's normalization.
   * - ``:conditional-effects``
     - Supported: ``when`` and ``forall`` effects.
   * - ``:derived-predicates``
     - Supported: axioms in the domain and the task.
   * - ``:numeric-fluents``, ``:fluents``
     - Supported: numeric conditions (``=``, ``!=``, ``<``, ``<=``, ``>``, ``>=``) and effects (``assign``,
       ``increase``, ``decrease``, ``scale-up``, ``scale-down``) on fluent functions. An initial value may be an expression
       over numbers and other functions' initial values, which loki evaluates to a number.
   * - ``:action-costs``
     - Supported: ``total-cost``, which only ``increase`` may change, also together with ``total-time`` in a temporal
       domain (a metric reads both). loki adds unit costs where a domain has none.
   * - ``:non-deterministic``
     - Supported: ``oneof`` effects, nested in any way, also under ``forall`` and ``when``.
   * - ``:probabilistic-effects``
     - Supported: ``probabilistic`` effects, nested in any way, also with ``oneof``.
   * - ``:durative-actions``
     - Supported: conditions ``at start``, ``at end`` and ``over all``, effects ``at start`` and ``at end``, a ``when``
       whose condition is at the start or over all (or both, and at the end) and whose effect is at the end, ``?duration``
       in any effect expression of an action whose start fixes it (an equality, not timed at the end), and the
       ``total-time`` metric (the makespan). ``?duration`` in a condition, or in an effect of an action whose duration
       its start leaves open, is rejected (``ValueError``).
   * - ``:duration-inequalities``
     - Supported: duration constraints that bound ``?duration`` by an expression without it (``=``, ``<=``, ``>=``,
       ``<``, ``>``, ``!=``; a ``!=`` splits the action into one variant with ``<`` and one with ``>``), at the start or
       at the end. A duration constraint with ``?duration`` inside an expression is rejected (``ValueError``).
   * - ``:timed-initial-literals``
     - Supported. A predicate that only timed initial literals change is fluent. A task with timed initial literals
       can use ``total-time`` even if it has no durative actions.
   * - ``:constraints``, ``:trajectory-formulas``, ``:preferences``
     - Not supported (PDDL 3): a task with constraints, a goal's modal parts, preferences or ``is-violated`` is rejected
       (``ValueError``).
   * - ``:rewards``, ``:mdp``
     - Supported: the ``(reward)`` fluent is an ordinary numeric fluent, a step's reward its change (``reward(from_state,
       to_state)``); the goal reward
       is the task's (``goal_reward``); probabilistic initial states are the initial distribution (the successor of the
       initial node by the initial transition: ``Environment.successor(initial_node, initial_transition)``).
   * - ``:object-fluents``, ``:continuous-effects``
     - Not parsed by loki.

Durations
---------

A durative action's duration is not chosen when it starts: it lies within the bounds its duration constraints give
(evaluated when it starts, and those timed at the end when it ends), ``t_end - t_start`` in the state's temporal network
once the action ends. tyr reads ``?duration`` only where it is a number: in the effects of an action whose start fixes
it by an equality. Values therefore never depend on a duration still open. Of the 92 IPC temporal domains, none reads
``?duration`` elsewhere (the four that read it in effects fix it at the start).

A ``when`` whose condition is at the start or over all and whose effect is at the end is enabled at the start where the
start part holds (``Timeline.enabled``, part of the state), disabled when the over-all part fails while the action
runs, and applied at the end where the end part holds.

A state carries its temporal network, not fixed times; a plan gets a schedule (``Plan.times()``: each step's time;
``Plan.durations()``: each start's duration): its steps are replayed with each happening's network recorded into one
over all of the plan's happenings, and the schedule is its earliest times (strict bounds strictly). The searches,
``replay_plan`` and ``replay_transitions`` (``Environment.replay_transitions``: through labeled nodes' labels) give
every temporal plan its schedule, which validates it (``schedule_plan``).

Search and replay require every timed initial literal due by the plan's finish time, using tyr's floating-point
tolerance at the boundary. Literals with the same timestamp happen together. The state's ``Timeline`` records the
unprocessed literals already due as the range ``[next_timed_literal, due_timed_literals_end)`` in the task's time order.
Paths with different ranges stay distinct even if the temporal network has dropped their latest happening. Elapsed
time alone does not distinguish states. Search validates the schedule before reporting a solution to event handlers.

Once all actions finish, the goal must remain true after every later group of timed literals: the plan's final state
follows every timed literal, and a plan's makespan is the earliest time after its actions from which the goal holds
(Haslum et al., *An Introduction to the Planning Domain Definition Language*, 2019, section 5.3, after Edelkamp and
Hoffmann, 2004). The default goal strategy checks those groups on a copy of the state, recomputing derived predicates
when the goal uses them. A custom goal strategy decides its own goal, and validating the plan checks the task's. If a
later group breaks the goal, search continues. For example, if the last action ends at time 1 and the goal is lost at 3
and restored at 5, the plan includes the timed transitions at 3 and 5. Replay requires those transitions explicitly. A
harmless event at 9 can remain pending.

Once all actions are closed, search stops expanding a path if the next required timed transition cannot be scheduled.
With preferred actions enabled, lazy GBFS prefers candidates that have reached the goal conditions and still need to
process due timed transitions.

The metric
----------

A node accumulates ``total-cost`` (the actions' costs, one per transition without a metric) and ``total-time`` (elapsed
time) in ``Node.accumulators()``, and its metric is the task's metric expression over them and the state. Nodes and
plans expose the metric's value (``metric()``), its direction (``direction()``: ``maximize`` as the task gives it) and
a cost to minimize (``cost()``: the metric, negated under ``maximize``).

A plan's ``total-time`` is the earliest time at or after all scheduled actions finish from which the goal stays true.
The makespan of a resumed plan is at least the supplied node's elapsed time. In the example above, an explicitly
replayed harmless event at 9 still appears in ``Plan.times()`` and advances the final node's clock to 9. The plan's
metric uses the makespan of 5.

The search algorithms minimize one number per state: of two paths to a state they keep the one with the smaller value.
``total-cost`` is an accumulator (a value of the path, not of the state) only where the domain declares
``:action-costs``, whose metric is a nonnegative linear combination of ``total-cost`` and ``total-time`` and whose
``total-cost`` never decreases; otherwise it is an ordinary numeric function, which the states tell apart (the nodes'
``total-cost`` accumulator stays 0). ``total-time`` is always an accumulator, and the metric is assumed monotonic in it.
The searches reject a ``maximize`` task, and A* a transition that lowers the metric (a negative step cost), with which
it would not find an optimal plan (``ValueError``).

Environments
------------

A task's requirements decide which environments its successors can be generated in (``require``, in Python and C++,
rejects one that does not fit):

.. list-table::
   :header-rows: 1
   :widths: 22 78

   * - Environment
     - Tasks
   * - ``deterministic``
     - Without ``oneof`` and ``probabilistic`` effects. The search algorithms work in this environment.
   * - ``nondeterministic``
     - Without ``probabilistic`` effects.
   * - ``probabilistic``
     - Without ``oneof`` effects.
   * - ``general``
     - Any.

Temporal tasks (durative actions, timed initial literals) have successors in every environment: a temporal task without
``oneof`` and ``probabilistic`` effects has one outcome per transition, its deterministic successor state, and a
transition whose open over-all condition fails on the closed state is not applicable (``applicable``). A plan's labels
are transitions (an action applied or started, a durative action ended, the next timed initial literals).

The search algorithms take a temporal task in the deterministic environment: ``astar_eager`` and ``brfs`` (sequential
and parallel) and a sequential ``gbfs_lazy`` expand temporal states (a state's temporal network is part of its
identity), and under ``(minimize (total-time))`` a plan's cost is its makespan. A
parallel ``gbfs_lazy``, ``iw`` and ``siw`` reject a temporal task (``ValueError``): IW's novelty reads a state's atoms,
not its open actions. Of the heuristics, ``blind`` and ``goal count`` take a temporal task; the relaxed planning graph
heuristics (``add``, ``max``, ``FF``) and ``LM-cut`` reject one, as their relaxation reads no durative action, open
action or timed initial literal.

Nodes carry what solvers read: their state (its fluent facts, derived atoms, numeric values, temporal part with its
durations' bounds), their metric with its direction and cost, and their accumulators; an outcome where chance acts
carries its probability; what a step earns is ``reward(from_state, to_state)``, the change of ``(reward)`` (PPDDL). A
task whose initial state is uncertain (PPDDL's probabilistic initial effects) has an initial distribution in the
environments where nature acts (the successor of the initial node by the initial transition,
``Environment.successor(initial_node, initial_transition)``: an outcome per joint initial outcome, its probability
their product, summing to 1); the deterministic environment rejects it (``ValueError``).

Ground and lifted tasks support the same features; for a temporal task the grounder uses one binary variable per atom
instead of synthesizing finite-domain variables. The relaxed planning graph heuristics take unit action costs.
