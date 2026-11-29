Supported PDDL
==============

tyr reads PDDL through `loki <https://github.com/drexlerd/Loki>`__, which parses it, normalizes it and hands tyr the
normalized task (Helmert 2009, Section 4): typing and ``either`` types become static predicates, equality is
materialized, disjunctions are split into several actions, existential quantifiers become parameters and universal
quantifiers are expanded. A requirement tyr does not support is rejected with an error, never silently dropped.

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
     - Supported: ``total-cost``, which only ``increase`` may change. loki adds unit costs where a domain has none.
   * - ``:non-deterministic``
     - Supported: ``oneof`` effects, nested in any way, also under ``forall`` and ``when``.
   * - ``:probabilistic-effects``
     - Supported: ``probabilistic`` effects, nested in any way, also with ``oneof``.
   * - ``:durative-actions``
     - Supported: conditions ``at start``, ``at end`` and ``over all``, effects ``at start`` and ``at end``, and the
       ``total-time`` metric (the makespan).
   * - ``:duration-inequalities``
     - Supported: duration constraints comparing ``?duration`` with ``=``, ``<=``, ``>=``, ``<``, ``>`` or ``!=`` (a
       ``!=`` splits the action into one variant with ``<`` and one with ``>``).
   * - ``:timed-initial-literals``
     - Supported: a predicate that only timed initial literals change is fluent.
   * - ``:preferences``, ``:constraints``, ``:trajectory-formulas``
     - Not supported yet (rejected).
   * - ``:rewards``, ``:mdp``
     - Not supported yet: a goal reward and probabilistic initial states are rejected.
   * - ``:object-fluents``, ``:continuous-effects``
     - Not supported (loki does not parse them).

Not supported yet
-----------------

These constructs are parsed by loki and rejected by tyr with an error (each is PDDL 2.1, 3.0 or PPDDL, except where
noted):

- ``?duration`` in an effect (an effect that depends on the action's duration);
- ``?duration`` in a condition, e.g. ``(at start (>= (fuel) (* ?duration (burn-rate))))`` (a condition on the chosen
  duration; not in the PDDL 2.1 grammar, but not expressible as a duration constraint in general);
- a ``when`` in a durative action whose condition is at its start and whose effect is at its end;
- ``total-cost`` together with ``total-time`` in a temporal domain;
- preferences and ``is-violated``, domain and task constraints (PDDL 3.0);
- probabilistic initial states and a goal reward (PPDDL).

The metric's direction is read but not used: tyr minimizes, so a ``maximize`` metric is not supported yet either.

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
identity), and under ``(minimize (total-time))`` a plan's cost is its makespan. A parallel ``gbfs_lazy``, ``iw`` and
``siw`` reject a temporal task (``ValueError``): IW's novelty reads a state's atoms, not its open actions. Of the
heuristics, ``blind`` and ``goal count`` take a temporal task; the relaxed planning graph heuristics (``add``, ``max``,
``FF``) and ``LM-cut`` reject one, as their relaxation reads no durative action, open action or timed initial literal.

Ground and lifted tasks support the same features; for a temporal task the grounder uses one binary variable per atom
instead of synthesizing finite-domain variables. The relaxed planning graph heuristics take unit action costs.
