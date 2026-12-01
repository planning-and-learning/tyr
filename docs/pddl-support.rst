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
       in any condition and effect expression (nonlinear ones too), and the ``total-time`` metric (the makespan).
   * - ``:duration-inequalities``
     - Supported: any duration constraints (``=``, ``<=``, ``>=``, ``<``, ``>``, ``!=``), also with ``?duration`` in
       an expression (a ``!=`` between ``?duration`` and an expression splits the action into one variant with ``<``
       and one with ``>``).
   * - ``:timed-initial-literals``
     - Supported: a predicate that only timed initial literals change is fluent.
   * - ``:constraints``, ``:trajectory-formulas``
     - Supported: domain and task constraints and a goal's modal parts (PDDL 3.0: ``at end``, ``always``, ``sometime``,
       ``within``, ``at-most-once``, ``sometime-after``, ``sometime-before``, ``always-within``, ``hold-during``,
       ``hold-after``), nested in any way with the future and past operators of ``:trajectory-formulas`` (``next``,
       ``weak-next``, ``until``, ``release``, ``yesterday``, ``weak-yesterday``, ``since``, ``triggers``, ``once``,
       ``historically``, each with an interval), ``and``, ``or``, ``not``, ``forall`` and ``exists``.
   * - ``:preferences``
     - Supported: precondition preferences (of an action, at a durative action's start, over all and at its end), goal
       preferences and constraint preferences, named and anonymous, universal ones per binding; ``is-violated`` in the
       metric.
   * - ``:rewards``, ``:mdp``
     - Supported: the ``(reward)`` fluent is an ordinary numeric fluent, an outcome's reward its change; the goal reward
       is the task's (``goal_reward``); probabilistic initial states are the initial distribution
       (``Environment.initial_successor()``).
   * - ``:object-fluents``, ``:continuous-effects``
     - Not parsed by loki.

Durations
---------

A durative action's duration is not chosen when it starts: it is a variable within the bounds its duration constraints
give, ``t_end - t_start`` in the state's temporal network once the action ends. Where a condition, a duration constraint
or an effect reads ``?duration``, its value is a number once the bounds fix the duration (``(= ?duration e)``), and an
expression over the duration variables otherwise: a fluent that such an effect changes holds that expression (its
numeric storage has no number for it: ``Timeline.values`` holds its value), and a condition over it is a constraint
the state records. A state's temporal part holds the duration variables it still reads, the expressions, the values and
the constraints (``Timeline``); a constraint over one duration that is linear in it is folded into the network
(exact), the others are checked, with the network, by Z3 over the reals (nonlinear real arithmetic) when a new state has
them (``SuccessorGenerator.applicable``; a state with only numbers is never checked). A check without an answer within
the solver's timeout (``SuccessorGenerator.solver().options``, none by default) raises ``SolverUnknown`` (a ``RuntimeError``);
it is never taken as either answer. The goal is checked likewise where a state has such values. The solver compares as
tyr does (``ygg::FloatTolerance``: an equality and a non-strict bound within its tolerance, a strict bound beyond it),
so the two never disagree at a bound's edge.

Whether a conditional effect fires (an instantaneous one's, an end's, or a ``when`` timed at the start, over all or at
the end), or an axiom's derived atom holds, may depend on such a value: the schedule decides it. Each such condition
splits its transition into its cases: one where it holds (its constraint the successor's, its effect applied, the
atom derived) and one where it does not (its negation the successor's), each a successor of its own where its
constraints have a schedule (decided by folding, the solver only where folding does not decide them), in every
environment. The cases of several conditions are their combinations that have a schedule. A transition's label names its
case (``branch``: bit k is the side of the k-th condition it decided), so that a plan's replay takes it. An axiom's
derived atoms are those at one schedule of the state: its axiom conditions over such values are decided in it, each the
same at every schedule.

A ``when`` whose condition is at the start or over all and whose effect is at the end is enabled at the start where the
start part holds (``Timeline.enabled``, part of the state), disabled when the over-all part fails while the action
runs, and applied at the end where the end part holds.

A state carries constraints, not fixed durations; a plan gets a schedule (``Plan.times()``: each step's time;
``Plan.durations()``: each start's duration): its steps are replayed with what each happening requires recorded over all
of the plan's happenings, the goal's constraints with them, and one schedule meeting all is chosen (the network's
earliest times, or the solver's model where constraints over durations are left; strict bounds strictly). The searches,
``replay_plan`` and ``replay_transitions`` (``Environment.replay_transitions``: through labeled nodes' labels) give
every temporal plan its schedule, which validates it (``schedule_plan``).

The metric
----------

A node accumulates ``total-cost`` (the actions' costs; one per transition without a metric) and ``total-time`` (the
makespan) (``Node.accumulators()``), and its metric is the task's metric expression over them and the state. Nodes and
plans expose the metric's value (``metric()``), its direction (``direction()``: ``maximize`` as the task gives it) and
a cost to minimize (``cost()``: the metric, negated under ``maximize``).

An action cost may depend on a duration not fixed yet: the part of ``total-cost`` it adds is an expression its state
holds (``Timeline.pending_total_cost``; a number in the accumulator once the durations it reads are fixed). A node
exposes its total-cost and its metric as expressions over its state's durations (``total_cost_expression()``,
``metric_expression(monitors)``; ``metric_fixed()`` whether the metric is a number). A plan's metric and total-cost are then
their values at its schedule, which minimizes the metric (direction-normalized) where Z3's Optimize decides that exactly
(linear constraints and metric, an optimum attained: ``Plan.schedule_optimal()``); otherwise the schedule is one meeting
the plan, not proven optimal.

The search algorithms minimize one number per state: they reject a ``maximize`` task, a metric that combines an
accumulator with more (``ValueError``), and a node whose metric depends on durations not fixed yet when they reach it
(``ValueError``; ``Node.metric_fixed``).

Formulas over the state trajectory
----------------------------------

A task's formulas over the state trajectory (its domain's and its own constraints, its goal's modal parts, and each goal
preference as ``(preference name (at end condition))``) are kept as they are (``Task.constraints()``,
``Domain.constraints()``: a record per operator, by its shape: ``StateConstraint``, ``MultiConstraintAnd``,
``QuantifiedConstraintForall``, ``UnaryConstraintAlways``, ``BinaryConstraintSometimeAfter``,
``BoundedConstraintWithin``, ``BoundedBinaryConstraintAlwaysWithin``, ``IntervalConstraintHoldDuring``,
``IntervalBinaryConstraintUntil``, ``PreferenceConstraint`` and the others of these shapes; each goal description a
derived atom, its axioms the task's). They are monitored state by state, one monitor per top-level conjunct, without
automata built up front and without a product of them: a monitor's state is its formula progressed through the states so
far (with simplification), itself a constraint record inserted into the task's repository when a state first reaches it
(``Task.monitor_formula``): each operator progresses by its own rule, and its record's ``anchor`` marks an instance of
it (a window anchored at a timepoint, a past operator's memory entry beside the operator). A monitor with quantifiers in front of its formula is never grounded: a binding is tracked
only once its formula left the one every other binding has (sparse), the bindings a state touches are those a derived
atom of the formula holds of, and whether the formula holds counts the others from the number of objects. Quantifiers
inside a formula's temporal operators are expanded as progression reaches them.

A state's monitors are part of its identity (``monitors()``: ``Monitors``, empty in every state of a
task without constraints and precondition preferences). A successor's monitors are its parent's stepped through the
parent's state. A node is a goal node where the goal holds and every hard formula holds if the plan ends there; a
successor whose hard formula can no longer hold is a dead end: it is not generated (where nature acts: its outcome
fails; ``SuccessorGenerator.applicable``). Time is the number of states in a task without durative actions (a window
counts states) and the temporal network's in a temporal one. There the trajectory has one state per time, as in PDDL 3
(Gerevini & Long 2005: the state after all happenings at a time): a transition's happening is either at its parent's
time (the parent is then no state of the trajectory, its monitors stay as they are) or strictly after it, and both are
cases of the transition. A condition a window puts on the time of a state is decided by the network, or else splits the
transition into its cases (its label's ``branch``), each constraining the network; a transition decides a condition
once, whichever of its outcomes reads it. A window under a future operator is anchored at the timepoint it opens at (an
``ANCHOR`` role of the temporal part). A goal's check and a preference's count try every case of the conditions the
network leaves open on a copy of it: a goal where every hard formula holds in some schedule, the count of the schedule
with the fewest violations. A state of a temporal task is not checked for a dead end beyond its transition (a happening
at its time may still follow).

Preferences count their violations (``Node.preference_violations(monitors)``, by preference: ``Task.preferences()``):
a precondition preference each application that violates it (each binding of a universal one), a goal or constraint
preference where it does not hold if the plan ends at the node. ``is-violated`` in the metric reads them: a node's metric
that reads it is not fixed (``metric_fixed()``), its value ``metric_expression(monitors)``. The monitor program
(``MonitorProgram``, made from the task as an axiom evaluator is) steps the formulas over the state trajectory: an
environment and a goal strategy take it, and the readers above. The search algorithms reject a metric that reads
``is-violated`` (``ValueError``): it is no path cost.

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
identity), and under ``(minimize (total-time))`` a plan's cost is its makespan (with constraints over durations the
solver checks, a node's makespan is the network's earliest schedule: a lower bound; the plan's schedule is exact). A
parallel ``gbfs_lazy``, ``iw`` and ``siw`` reject a temporal task (``ValueError``): IW's novelty reads a state's atoms,
not its open actions. Of the heuristics, ``blind`` and ``goal count`` take a temporal task; the relaxed planning graph
heuristics (``add``, ``max``, ``FF``) and ``LM-cut`` reject one, as their relaxation reads no durative action, open
action or timed initial literal.

Nodes carry what solvers read: their state (its fluent facts, derived atoms, numeric values, temporal part with its
durations, and monitors), their metric with its direction and cost, their accumulators, and, where they depend on
durations not fixed yet, their metric and total-cost as expressions; an outcome where nature acts carries its
probability and its reward (the change of ``(reward)``, PPDDL). A task whose initial state is uncertain (PPDDL's
probabilistic initial effects) has an initial distribution in the environments where nature acts
(``Environment.initial_successor()``: an outcome per joint initial outcome, its probability their product, summing to
1); the deterministic environment rejects it (``ValueError``).

Ground and lifted tasks support the same features; for a temporal task the grounder uses one binary variable per atom
instead of synthesizing finite-domain variables. The relaxed planning graph heuristics take unit action costs.
