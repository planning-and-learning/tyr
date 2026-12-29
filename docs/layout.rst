Layout
======

tyr has the layout every library of the chain has
(`brokkr: Layout <https://planning-and-learning.github.io/brokkr/directory_layout.html>`__): its public headers are
under ``include/tyr/``, one directory per component, and ``src/``, ``tests/unit/``, ``benchmarks/``,
``python/src/pytyr/`` and ``python/tests/`` mirror them. This page names tyr's components, shows the directories of
its headers and of its Python bindings, and says what decides the directory of a file in planning.

Components
----------

A component is a directory of ``include/tyr/`` and, where it is bound, the directory of the same name in
``python/src/pytyr/``, which is its Python module.

.. list-table::
   :header-rows: 1
   :widths: 14 22 20 44

   * - Component
     - Headers
     - Python module
     - What it holds
   * - datalog
     - ``include/tyr/datalog/``
     - ``pytyr.datalog``
     - The Datalog solver.
   * - formalism
     - ``include/tyr/formalism/``
     - ``pytyr.formalism``
     - The records a program and a task are made of, and what is read off them before they are solved.
   * - planning
     - ``include/tyr/planning/``
     - ``pytyr.planning``
     - What is built on a planning task: its states, the transitions between them, what an environment makes of a
       transition, and the algorithms that search.

Beside the components, ``include/tyr/`` has three headers: ``tyr.hpp`` includes everything, ``declarations.hpp`` has
the task kinds (``GroundTag``, ``LiftedTag``) and what every component names, and ``containers.hpp`` the containers
the components share.

Two rules hold in every component.

**The task kind is the innermost directory.** ``ground/`` or ``lifted/`` inside a component, at any depth, holds what
exists for that kind only. What is written once for both kinds (a template over ``Kind``) is not in either.

**A directory of the Python tree binds, is imported, or both.**

- It *binds* where it mirrors a header directory: it holds ``<name>.hpp``, a function template that binds its headers
  into a module it is given, and ``<name>.cpp`` for what is bound once or instantiated in a source of its own.
- It *is imported* where it holds ``__init__.py``, which imports the module's names from the extension, and
  ``module.cpp``, which instantiates the binders for this module and defines its submodules.

A component's root is both: ``python/src/pytyr/datalog/`` mirrors ``include/tyr/datalog/`` and is ``pytyr.datalog``.
Below the root the two are the same directory where the modules follow the headers (datalog), and different
directories where they are ordered differently (planning). A module's stubs are generated at install; only
``pytyr/__init__.pyi`` is written by hand.

Headers
-------

.. code-block:: text

   include/tyr/
   ├── datalog/                        rule evaluation and the bottom-up solver, for both kinds
   │   ├── policies/                   annotation, termination, rule cost, aggregation
   │   ├── statistics/
   │   ├── ground/                     the ground program, rule instances and scheduler
   │   │   ├── contexts/
   │   │   └── workspaces/
   │   └── lifted/                     the lifted program, rule instances and scheduler
   │       ├── contexts/
   │       ├── workspaces/
   │       └── kckp/                   a technique of evaluating a rule: by vefr's k-cliques in k-partite graphs
   │           ├── contexts/           the rule's execution context under this technique
   │           └── workspaces/         the rule's workspace under this technique
   ├── formalism/                      terms, atoms, literals, conditions, operators: what both languages share
   │   ├── analysis/                   what both analyses share: a variable's domain
   │   ├── datalog/                    a Datalog program's records
   │   │   └── analysis/               read off a program: variable domains, stratification, listeners
   │   ├── planning/                   a planning task's records
   │   │   ├── analysis/               read off a task: the variable domains of its actions and axioms
   │   │   └── invariants/
   │   └── unification/
   └── planning/
       ├── tasks/                      a task and what it owns
       │   ├── ground/                 the ground task
       │   └── lifted/                 the lifted task and its grounder
       ├── states/                     a state, its repository, its delta
       │   ├── ground/                 nothing yet
       │   ├── lifted/                 nothing yet
       │   └── storages/               how a state's parts are stored
       │       ├── ground/
       │       ├── lifted/
       │       └── policies/           the pools of each encoding, as trees or whole
       │           ├── ground/
       │           └── lifted/
       ├── axioms/                     extending a state by its derived atoms
       │   ├── ground/                 sources only
       │   └── lifted/                 sources only
       ├── programs/                   the Datalog programs of both kinds: axioms, relaxed planning graph
       │   ├── ground/                 sources only: a ground task has no program of its own
       │   └── lifted/                 the applicable actions of a state, grounding the task
       ├── heuristics/                 estimates that read a state and hold in every environment
       │   ├── ground/                 sources only
       │   └── lifted/                 sources only
       ├── nodes/                      a node: a state and its metric value
       │   ├── ground/                 nothing yet
       │   └── lifted/                 nothing yet
       ├── strategies/                 goal and pruning strategies that test a state in every environment
       │   ├── ground/                 nothing yet
       │   └── lifted/                 nothing yet
       ├── successors/                 generating them: the generator of each kind, written for every environment
       │   ├── ground/                 the ground generator and its match_tree/
       │   └── lifted/                 the lifted generator
       └── environments/               what a successor is in each environment, and what is done with it
           ├── successors/             what several environments share: records and steps over outcomes
           ├── deterministic/
           │   ├── nodes/              the labeled node
           │   ├── plans/              the plan
           │   ├── successors/         the successor state and its steps
           │   ├── heuristics/         estimates this environment defines: nothing yet
           │   ├── strategies/         strategies this environment defines: nothing yet
           │   └── algorithms/         the searches: astar_eager, brfs, gbfs_lazy, iw, siw, serialized
           │       ├── <algorithm>/    an algorithm's event handler and statistics
           │       ├── search_space/   search nodes and plan extraction, sequential and parallel
           │       └── state_routing/  which worker owns a state (parallel search)
           ├── nondeterministic/
           │   ├── successors/         the outcome without a probability
           │   └── ...                 nodes/, plans/, heuristics/, strategies/, algorithms/: nothing yet
           ├── probabilistic/
           │   ├── successors/         nothing yet: what it has, it shares
           │   └── ...
           └── general/
               ├── successors/         the distribution, the successor as its distributions
               └── ...

The tree shows every directory ``datalog/`` and ``planning/`` may have, whether or not it holds a file today:
``ground/`` and ``lifted/`` wherever something can exist for one kind only, and each of the four environments. An
environment's directory has the components of ``planning/`` again (``nodes/``, ``successors/``, ``heuristics/``,
...), each holding what is that environment's own, and each may have ``ground/`` and ``lifted/`` in turn.
"Nothing yet" marks a directory no file is in; "sources only" one that ``src/`` has and ``include/tyr/`` does not,
because the header is one template for both kinds and only its definition is per kind. A directory is created with
its first file.

``datalog/lifted/kckp/`` is one technique of evaluating a lifted rule: by the k-cliques of a k-partite graph, which
vefr enumerates (``vefr/kckp/``). The rule's execution context and workspace hold that enumeration and the rule's
consistency graph, so they are the technique's, in ``contexts/`` and ``workspaces/`` of its own. Another technique
gets a directory beside it.

A record ``<name>`` is the three files ``<name>_data.hpp``, ``<name>_builder.hpp`` and ``<name>_view.hpp``, side by
side. ``formalism/`` has no ``ground/`` or ``lifted/``: there the kind is a template argument of a record
(``Action<LiftedTag>``), and a record is written once for both.

Python
------

A directory with an ``__init__.py`` is the module of its path: ``python/src/pytyr/datalog/ground/`` is
``pytyr.datalog.ground``. In planning the modules are ordered by task kind first, unlike the headers: the bindings
instantiate every template per kind, so ``ground`` and ``lifted`` are two sets of classes, and a program picks its
kind once. So in ``python/src/pytyr/planning/`` the directories that bind (as the headers) and the directories that
are imported (kind first) are different ones; in datalog they are the same, and in formalism only the root is
imported: one module has every record, the kind in the class name (``ActionLiftedDeterministic``, ``ActionVariantGround``).

A binder that is written once for both kinds is a template over ``Kind`` in the directory of its headers, and each
kind's ``module.cpp`` instantiates it: the binder in ``programs/`` binds the axiom program of ground tasks when
``ground/module.cpp`` calls it with ``GroundTag``. So what is bound for ground tasks is not in a ``ground/``
directory among the binders; ``ground/`` or ``lifted/`` there holds only a binder of what that kind alone has.

.. code-block:: text

   python/src/pytyr/                   pytyr
   ├── datalog/                        pytyr.datalog
   │   ├── ground/                     pytyr.datalog.ground
   │   └── lifted/                     pytyr.datalog.lifted
   ├── formalism/                      pytyr.formalism
   │   ├── datalog/                    binds
   │   └── planning/                   binds
   └── planning/                       pytyr.planning: what is of no kind or environment (the transition record)
       ├── <component>/                binds: every directory of include/tyr/planning/, ground/ and lifted/ too
       │   └── ...
       ├── ground/                     pytyr.planning.ground: what is no environment's own, of ground tasks
       │   ├── deterministic/          labeled nodes, plans, successor functions
       │   │   └── <algorithm>/        astar_eager, brfs, gbfs_lazy, iw, siw
       │   ├── nondeterministic/       outcome nodes, successors, successor functions
       │   │   └── <algorithm>/        nothing yet
       │   ├── probabilistic/          as nondeterministic/
       │   │   └── <algorithm>/        nothing yet
       │   └── general/                with distributions
       │       └── <algorithm>/        nothing yet
       └── lifted/                     pytyr.planning.lifted: the same, of lifted tasks
           ├── deterministic/
           │   └── <algorithm>/
           ├── nondeterministic/
           │   └── <algorithm>/
           ├── probabilistic/
           │   └── <algorithm>/
           └── general/
               └── <algorithm>/

Planning
--------

Three questions decide the directory of a file in ``planning/``, asked in this order:

1. **Is it one environment's own?** Then it is under ``environments/``, in the directory of its environment, in
   the component it would be in otherwise (``environments/deterministic/nodes/`` for the labeled node). What is the
   same in every environment, or written once for all of them (the successor generator, a template over ``E``), is
   in the component directly (``nodes/``, ``successors/``).
2. **Does it exist for one task kind only?** Then it is in a ``ground/`` or ``lifted/`` directory inside its
   component.
3. **Which form of a record is it?** Its data, its builder or its view: three files side by side.

What is no environment's own
~~~~~~~~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 22 78

   * - Directory
     - What it holds
   * - ``tasks/``
     - ``Task<Kind>``: the task of each kind, and the lifted task's grounder, which makes the ground one.
   * - ``states/``
     - The state record (data, builder, view), ``StateRepository<Kind>``, which registers states, the delta between
       two states, and under ``storages/`` the records a state's facts, atoms, numeric values and temporal parts are
       stored as, with the storage policies.
   * - ``axioms/``
     - ``AxiomEvaluator<Kind>``: extends a state by its derived atoms (``ExtendedState<Kind>``, which nothing stores).
   * - ``programs/``
     - The Datalog programs planning builds from a task: for the axioms, for the relaxed planning graph, and (lifted)
       for grounding actions.
   * - ``heuristics/``
     - ``Heuristic<Kind, V>`` and the estimates that read only a state: blind, goal count, the relaxed planning graph
       ones, LM-cut; and the landmark count, which also reads the path to it.
   * - ``landmarks.hpp``
     - ``compute_fact_landmarks<Kind>``: the literals that every plan makes true, and which hold directly before which.
   * - ``nodes/``
     - The node record: a state with its metric value, and the functions that make one (the initial node, the node
       of a state). A node is what a transition leaves from and, in every environment, what an outcome arrives at.
   * - ``strategies/``
     - The goal and the pruning strategies that test a state, whichever search asks in whichever environment.
   * - ``successors/``
     - Generating successors: the transition label (which action binding is applied, started or ended), the
       ``SuccessorGenerator``, applicability, and the fired effects of a happening (collected, then applied). The generator enumerates the
       transitions of a node and writes the successor of one in the environment asked for
       (``generate_successor<E>``): one piece of code for all environments, so it is no environment's own.

Environments
~~~~~~~~~~~~

An environment says who acts after the agent has chosen a transition, and so what the successor of a transition is.
It is the first template argument of everything under ``environments/`` (``Successor<E, Kind>``,
``successors<E>``).

.. list-table::
   :header-rows: 1
   :widths: 18 30 26 26

   * - Directory (tag)
     - Who acts after the agent
     - A transition's successor
     - Its own
   * - ``deterministic/`` (``DeterministicTag``)
     - Nobody.
     - One node.
     - ``nodes/``: the labeled node. ``plans/``: the plan, a sequence of labeled nodes. ``successors/``: the
       successor state and its steps (lookup, applicability, registration). ``algorithms/``: the searches.
   * - ``nondeterministic/`` (``NondeterministicTag``)
     - A transition has several outcomes, all listed, without probabilities (``oneof`` effects).
     - Outcomes.
     - ``successors/``: the outcome node without a probability.
   * - ``probabilistic/`` (``ProbabilisticTag``)
     - All of a transition's outcomes listed, each with its probability (``probabilistic`` effects).
     - Outcomes whose probabilities sum to 1.
     - Nothing yet: what it has, it shares.
   * - ``general/`` (``GeneralTag``)
     - All of a transition's distributions over outcomes listed, each with all its outcomes and their probabilities
       (both effects, in any nesting).
     - Distributions of outcomes.
     - ``successors/``: the distribution, the successor as its distributions.

What several environments share is defined once, in ``environments/successors/``, as a template over the concept
that names them. An environment's directory holds only what is its own, so ``probabilistic/`` has no file yet: its
two records and its steps are shared.

.. list-table::
   :header-rows: 1
   :widths: 26 30 44

   * - Concept
     - Environments
     - What they share
   * - ``OutcomeEnvironment``
     - nondeterministic, probabilistic
     - The successor: its label and its outcomes.
   * - ``ChanceEnvironment``
     - probabilistic, general
     - The outcome node that carries its probability.
   * - ``NatureEnvironment``
     - nondeterministic, probabilistic, general
     - The steps over a successor's outcomes: lookup, applicability, registration.

The environments are not under ``ground/`` and ``lifted/`` because nearly all of an environment is written once for
both kinds: its records, its functions and its algorithms are templates over ``Kind``.

Algorithms
~~~~~~~~~~

The search algorithms are under ``deterministic/algorithms/``: each searches for a plan, a sequence of labeled nodes,
which only the deterministic environment has. An algorithm is one header (``astar_eager.hpp``) and a directory of the
same name for its event handler and statistics; what several algorithms use (the search space, the state routing of
parallel search) has a directory of its own beside them, and the search result, which holds a plan, is with them. A
search of another environment goes under
that environment's ``algorithms/``.

An algorithm, or a part of one, that exists for one kind only is in the kind's directory, innermost as everywhere:

.. code-block:: text

   environments/deterministic/algorithms/
   ├── astar_eager.hpp             written once for both kinds
   ├── astar_eager/
   │   └── lifted/                 a part of it that exists for lifted tasks only
   └── lifted/
       └── <algorithm>.hpp         a whole algorithm that exists for lifted tasks only

Heuristics and strategies
~~~~~~~~~~~~~~~~~~~~~~~~~

A heuristic is placed by its definition, not by the search that uses it. One that reads only a state and means the
same in every environment is in ``planning/heuristics/``: the relaxed planning graph ones and LM-cut relax every
outcome of an action's choices, so their value is a best case that holds whoever acts after the agent. One whose
value an environment defines (an expected cost under chance, a worst case against an adversary), or that reads a
successor's outcomes, is in ``environments/<environment>/heuristics/``.

A strategy is placed the same way. A goal or a pruning strategy that tests a state alone is in
``planning/strategies/``; one that an environment defines (a goal over a successor's outcomes, pruning by a
property of a plan) is in ``environments/<environment>/strategies/``.

Sources, tests and benchmarks
-----------------------------

``src/``, ``tests/unit/``, ``benchmarks/`` and ``python/tests/`` have the directories of ``include/tyr/``: a source, a
test and a benchmark are in the directory of the header they belong to. A Python test is there too, whichever module
it imports what it tests from (``python/tests/planning/heuristics/lifted/``).

- A source of one kind is in ``ground/`` or ``lifted/`` although its header is not, where a template is instantiated
  or defined per kind (``src/planning/axioms/ground/``, ``src/planning/heuristics/lifted/``). So ``src/`` has kind
  directories the headers lack: the axiom and the relaxed planning graph program are each one class template in
  ``include/tyr/planning/programs/``, whose constructor is defined per kind in ``src/planning/programs/ground/`` and
  ``src/planning/programs/lifted/``.
- A header that only the sources use is in ``src/``, in the directory of the sources that include it
  (``src/planning/environments/deterministic/algorithms/search_engine/``).

Checks
------

brokkr's layout rules decide part of this page (``python -m pybrokkr.rules L1``): a directory under ``tests/unit/``
and ``benchmarks/`` names a component that exists under ``include/tyr/`` or ``src/``, and so does a directory of
``python/src/pytyr/`` that binds; a module directory, with an ``__init__.py`` and no binding source but
``module.cpp`` and ``module.hpp``, is exempt (L1.3). A unit test includes a header of its component (L1.5), and no
header includes itself through others (I4). No check decides which directory a header belongs to: the three
questions above do.
