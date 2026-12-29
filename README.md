# Tyr: Generalized Planning in C++20 and Python

Tyr is designed to address several challenges in modern planning systems:

1. **Grounded and lifted planning, one API**: switch between them with a single type, and every algorithm and heuristic comes along.

2. **Prototype in Python, run at C++ speed**: fully typed Python bindings over a high-performance C++ core, from off-the-shelf search to your own algorithm built step by step.

3. **Expressive planning formalisms**: classical, numeric, nondeterministic, probabilistic, and temporal planning, and their combinations (see [Supported PDDL Features](https://planning-and-learning.github.io/tyr/pddl-support.html)).

4. **Search out of the box**: breadth-first search, (weighted) A*, GBFS, IW and SIW, with classic heuristics from goal count and landmark count to LM-cut.

5. **From laptop to cluster**: run the searches in parallel, either K-parallel with threads in shared memory or hash-distributed over threads in shared memory, MPI processes in distributed memory, or both.

6. **Learning meets planning**: work with whole collections of tasks over a shared domain.

# Getting Started

The library consists of a **formalism** and a **planning** component. The formalism component is responsible for representing PDDL entities. The planning component provides functionality for implementing search algorithms, as well as the off-the-shelf searches and heuristics listed above. Below is a minimal overview of the Python and C++ APIs for implementing custom search algorithms.

## Python Interface

Pytyr is available at [PyPI](https://pypi.org/project/pytyr/) and can be installed with `pip install pytyr`.

The Python interface for implementing search algorithms is:

```py
import pytyr.formalism as formalism
import pytyr.planning.lifted as lifted  # pytyr.planning.ground also exists

parser = formalism.Parser("domain.pddl")
task = lifted.Task(parser.parse_task("problem.pddl"))

axiom_evaluator = lifted.AxiomEvaluator(task)
state_repository = lifted.StateRepository(task)
successor_generator = lifted.SuccessorGenerator(task)

initial_node = state_repository.initial_node()
```

### Solve a task

The off-the-shelf searches run in the deterministic environment, which generates a task's successors;
[Generate successors](#generate-successors) describes all environments. Each option is a keyword with a default. Ctrl-C
ends a search with `KeyboardInterrupt`.

```py
from pytyr.planning import SearchBudget
from pytyr.planning.lifted.deterministic import gbfs_lazy

result = gbfs_lazy.find_solution(
    lifted.deterministic.Environment(task),  # over services of its own
    lifted.FFRPGHeuristic(task),
    gbfs_lazy.Options(random_seed=1, search_budget=SearchBudget(max_time=300.0)),  # seconds
)
if result.plan is not None:
    print(result.plan)
    for step in result.plan:  # also len(result.plan) and result.plan[0]
        action, node = step.label().binding(), step.node()  # no action (None) for timed initial literals
```

### Generate successors

An environment says what nature does once a transition is chosen. Each is a class built from the successor generator,
the state repository and the axiom evaluator, or from the task alone; building one checks that the task fits it
(`ValueError` otherwise). It generates (`successors`, `for_each_successor`, `successor`) and has its successor types;
everything else is done by the objects it was built from.

- `deterministic`: nothing; a task without `oneof` and probabilistic effects, temporal ones included. Each successor is
  a labeled node, its label a transition (an action applied or started, a durative action ended, the next timed initial
  literals).
- `nondeterministic`: a transition has several outcomes, all listed, without probabilities (`oneof`).
- `probabilistic`: all of a transition's outcomes listed, each with its probability (probabilistic effects).
- `general`: an adversary picks a distribution over outcomes, chance an outcome of it (both, in any nesting). Each
  successor is of the kind its shape is: deterministic (one distribution of one outcome), nondeterministic (several of
  one outcome each), probabilistic (one of several outcomes), or general (all its distributions, each with all its
  outcomes and their probabilities).

One call gives a node's successors. With interning (the default) their states are registered in the state repository and
the labels interned; with `insert=False` nothing is stored.

```py
# A task without oneof and probabilistic effects fits all four.
deterministic = lifted.deterministic.Environment(successor_generator, state_repository, axiom_evaluator)
nondeterministic = lifted.nondeterministic.Environment(successor_generator, state_repository, axiom_evaluator)
probabilistic = lifted.probabilistic.Environment(successor_generator, state_repository, axiom_evaluator)
general = lifted.general.Environment(successor_generator, state_repository, axiom_evaluator)

for successor in deterministic.successors(initial_node):
    label, node = successor.label(), successor.node()

# Without interning: the states are builders of their own.
for successor in deterministic.successors(initial_node, insert=False):
    label, node = successor.label(), successor.node()

for successor in nondeterministic.successors(initial_node):
    for outcome in successor.outcomes():
        node = outcome.node()

for successor in probabilistic.successors(initial_node):
    for outcome in successor.outcomes():
        node, probability = outcome.node(), outcome.probability()

by_kind = general.successors(initial_node)
for successor in by_kind.deterministic:
    node = successor.node()
for successor in by_kind.nondeterministic:
    for outcome in successor.outcomes():
        node = outcome.node()
for successor in by_kind.probabilistic:
    for outcome in successor.outcomes():
        node, probability = outcome.node(), outcome.probability()
for successor in by_kind.general:
    for distribution in successor.distributions():
        for outcome in distribution.outcomes():
            node, probability = outcome.node(), outcome.probability()
```

### Generate successors step by step

The steps apart, for implementing an algorithm. `for_each_successor` generates: it calls back with each successor, its
label its transition (borrowed during the call); a deterministic successor knows its parent and its changes to it. The
steps are the same in every environment and belong to the objects that do them: the state repository looks a successor's
states up (`find`: a state found registered gets its index) and stores the successor (`insert`: its states and its
label), the successor generator says whether it can happen (`applicable`: in a temporal task an over-all condition can
fail, evaluated with the axioms where it reads derived atoms, and where nature acts the failed outcomes are dropped;
otherwise it always can). A callback returns `True` to continue and `False` to stop (one that returns nothing
continues).

```py
successors = []


def visit_interned(successor) -> bool:
    state_repository.find(successor)  # the lookup
    if successor_generator.applicable(successor, state_repository, axiom_evaluator):
        successors.append(state_repository.insert(successor))  # its node and its label, interned
    return True  # continue: never stop (False stops)


deterministic.for_each_successor(initial_node, visit_interned)

own_successors = []


def visit(successor) -> bool:
    if successor_generator.applicable(successor, state_repository, axiom_evaluator):
        own_successors.append(successor.view(state_repository).clone())  # without interning: its state and label its own
    return True


deterministic.for_each_successor(initial_node, visit)

# One known transition (a plan replayed, a chosen action applied): None where it cannot happen.
for kept in successors:
    replayed = deterministic.successor(initial_node, kept.label())

# The steps are the same in every environment: one visitor serves them all.
interned = []


def keep(successor) -> bool:
    state_repository.find(successor)
    if successor_generator.applicable(successor, state_repository, axiom_evaluator):
        interned.append(state_repository.insert(successor))  # its outcomes and its label
    return True


nondeterministic.for_each_successor(initial_node, keep)
probabilistic.for_each_successor(initial_node, keep)
general.for_each_successor(initial_node, keep)  # each successor as the builder of its kind

# One known transition, as the builder of its kind: None where it cannot happen.
for kept in successors:
    replayed = general.successor(initial_node, kept.label())
```

### Reading a state

Each component of a state is a list to iterate over; atoms and function terms name their objects through their row.

```py
state = initial_node.state()

for atom in state.static_atoms():  # also fluent_atoms()
    name, objects = atom.predicate().name(), [obj.name() for obj in atom.objects()]

for term, value in state.fluent_fterm_values():  # also static_fterm_values()
    name, objects = term.function().name(), [obj.name() for obj in term.objects()]

for open_action in state.timeline().open():  # temporal: the durative actions started and not yet ended
    action, start = open_action.action(), int(open_action.start())
    min_duration, max_duration = open_action.duration().min.value, open_action.duration().max.value

cost, time, metric = initial_node.total_cost(), initial_node.total_time(), initial_node.metric()
```

A state holds no derived atoms. The axiom evaluator extends a node by them, for what reads them: heuristics and goal
strategies.

```py
node = axiom_evaluator.extend(initial_node)

for atom in node.state().derived_atoms():  # also static_atoms() and fluent_atoms()
    name, objects = atom.predicate().name(), [obj.name() for obj in atom.objects()]

h_value = lifted.FFRPGHeuristic(task).evaluate(node.state())
deterministic.for_each_successor(node, lambda successor: None)
```

Detailed examples are available in the `python/examples` directory:

- [`structures.py`](python/examples/formalism/planning/structures.py) – Parse and traverse all planning formalism structures.
- [`builder.py`](python/examples/formalism/planning/builder.py) – Create new planning formalism structures.
- [`invariants.py`](python/examples/formalism/planning/invariants.py) – Synthesize invariants, access candidate variable bindings, and match atoms through unification.
- [`astar_eager.py`](python/examples/planning/astar_eager.py) – Use and customize off-the-shelf search algorithms.
- [`gbfs_lazy.py`](python/examples/planning/gbfs_lazy.py) – Implement a custom search algorithm from scratch.
- [`distributed.py`](python/examples/planning/distributed.py) – Run hash-distributed A* across MPI processes, each with its own threads.


## C++ Interface

The C++ interface for implementing search algorithms is:

```cpp
#include <tyr/tyr.hpp>

using namespace tyr;
using namespace tyr::planning;
using Kind = LiftedTag;

auto parser = tyr::formalism::Parser("domain.pddl");
auto task = Task<Kind>::create(parser.parse_task("problem.pddl"));

auto axiom_evaluator = AxiomEvaluator<Kind>::create(task);
auto state_repository = StateRepository<Kind>::create(task);
auto successor_generator = SuccessorGenerator<Kind>::create(task);

const auto root = state_repository->initial_node();
```

### Solve a task

The off-the-shelf searches run in the deterministic environment, which generates a task's successors;
[Generate successors](#generate-successors-1) describes all environments.

```cpp
auto environment = Environment<DeterministicTag, Kind>(task);  // over services of its own
auto heuristic = FFRPGHeuristic<Kind>::create(task);
auto options = gbfs_lazy::Options<Kind> {};
options.random_seed = 1;
options.search_budget.max_time = std::chrono::minutes(5);

const auto result = gbfs_lazy::find_solution(environment, *heuristic, options);
if (result.plan)
{
    fmt::print("{}\n", *result.plan);
    for (const auto step : *result.plan)  // also result.plan->size() and (*result.plan)[0]
        const auto action = step.label().binding();  // no action (std::nullopt) for timed initial literals
}
```

### Generate successors

The environments are `Environment<E, Kind>` with `E` one of `DeterministicTag`, `NondeterministicTag`,
`ProbabilisticTag` and `GeneralTag`, as in Python; constructing one that does not fit the task throws
`std::invalid_argument`. The environments where nature acts (every one but the deterministic) are the
`NatureEnvironment` tags: their successors have outcomes, which the same steps register.

```cpp
// A task without oneof and probabilistic effects fits all four.
auto deterministic = Environment<DeterministicTag, Kind>(successor_generator, state_repository, axiom_evaluator);
auto nondeterministic = Environment<NondeterministicTag, Kind>(successor_generator, state_repository, axiom_evaluator);
auto probabilistic = Environment<ProbabilisticTag, Kind>(successor_generator, state_repository, axiom_evaluator);
auto general = Environment<GeneralTag, Kind>(successor_generator, state_repository, axiom_evaluator);

for (const auto& successor : deterministic.successors(root))
{
    const auto label = successor.label();
    const auto node = successor.node();
}

// Without interning: the states are builders of their own.
for (const auto& successor : deterministic.successors(root, /* insert = */ false))
{
    const auto label = successor.label();
    const auto node = successor.node();
}

for (const auto& successor : nondeterministic.successors(root))
    for (const auto outcome : successor.outcomes())
        const auto node = outcome.node();

for (const auto& successor : probabilistic.successors(root))
    for (const auto outcome : successor.outcomes())
    {
        const auto node = outcome.node();
        const auto probability = outcome.probability();
    }

const auto by_kind = general.successors(root);
for (const auto& successor : by_kind.deterministic)
    const auto node = successor.node();
for (const auto& successor : by_kind.nondeterministic)
    for (const auto outcome : successor.outcomes())
        const auto node = outcome.node();
for (const auto& successor : by_kind.probabilistic)
    for (const auto outcome : successor.outcomes())
    {
        const auto node = outcome.node();
        const auto probability = outcome.probability();
    }
for (const auto& successor : by_kind.general)
    for (const auto distribution : successor.distributions())
        for (const auto outcome : distribution.outcomes())
        {
            const auto node = outcome.node();
            const auto probability = outcome.probability();
        }
```

### Generate successors step by step

```cpp
auto successors = std::vector<OwnedSuccessorBuilderView<DeterministicTag, Kind>> {};
deterministic.for_each_successor(root,
                                 [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                                 {
                                     state_repository->find(successor);                     // the lookup
                                     if (successor_generator->applicable(successor, *state_repository, *axiom_evaluator))
                                         successors.push_back(state_repository->insert(successor));  // its node and its label, interned
                                     return true;  // continue: never stop (false stops)
                                 });

auto own_successors = std::vector<SuccessorBuilder<DeterministicTag, Kind>> {};
deterministic.for_each_successor(root,
                                 [&](SuccessorBuilder<DeterministicTag, Kind>& successor)
                                 {
                                     if (successor_generator->applicable(successor, *state_repository, *axiom_evaluator))
                                         own_successors.push_back(std::exchange(successor, {}));  // without interning: its state and label its own
                                     return true;
                                 });

// One known transition (a plan replayed, a chosen action applied): none where it cannot happen.
for (const auto& kept : successors)
    auto replayed = deterministic.successor(root, kept.label());

// The steps are the same where nature acts (NatureEnvironment): one visitor serves those environments.
const auto keep = [&]<NatureEnvironment E>(SuccessorBuilder<E, Kind>& successor)
{
    state_repository->find(successor);
    if (successor_generator->applicable(successor, *state_repository, *axiom_evaluator))
        state_repository->insert(successor);  // its outcomes and its label
    return true;
};
nondeterministic.for_each_successor(root, keep);
probabilistic.for_each_successor(root, keep);

// The general environment calls back with each successor as the builder of its kind: one visitor for every environment.
general.for_each_successor(root,
                           [&]<EnvironmentTag E>(SuccessorBuilder<E, Kind>& successor)
                           {
                               state_repository->find(successor);
                               if (successor_generator->applicable(successor, *state_repository, *axiom_evaluator))
                                   state_repository->insert(successor);
                               return true;
                           });

// One known transition, as the builder of its kind (a std::variant); none where it cannot happen.
for (const auto& kept : successors)
    auto replayed = general.successor(root, kept.label());
```

### Reading a state

As in Python, each component of a state is a range to iterate over, on the state unpacked.

```cpp
namespace formalism = tyr::formalism;

const auto state = root.state().unpack();

for (const auto atom : state.atoms(formalism::StaticTag {}))  // also FluentTag
{
    const auto name = atom.predicate().name().str();
    for (const auto object : atom.objects())
        const auto object_name = object.name().str();
}

for (const auto& [term, value] : state.fterm_values(formalism::FluentTag {}))  // also StaticTag
{
    const auto name = term.function().name().str();
    for (const auto object : term.objects())
        const auto object_name = object.name().str();
}

for (const auto open_action : state.timeline().open())  // temporal: the durative actions started and not yet ended
{
    const auto action = open_action.action();
    const auto start = open_action.start();
    const auto min_duration = open_action.duration().min.value;
    const auto max_duration = open_action.duration().max.value;
}

const auto cost = root.total_cost();
const auto time = root.total_time();
const auto metric = root.metric();
```

A state holds no derived atoms. The axiom evaluator extends a node by them, for what reads them: heuristics and goal
strategies.

```cpp
const auto node = axiom_evaluator->extend(root);

for (const auto atom : node.state().atoms(formalism::DerivedTag {}))  // also StaticTag and FluentTag
    const auto name = atom.predicate().name().str();

const auto h_value = FFRPGHeuristic<Kind>::create(task)->evaluate(node.state());
deterministic.for_each_successor(node, [](SuccessorBuilder<DeterministicTag, Kind>&) {});
```

## Technical Overview

- **PDDL frontend**: Tyr uses [Loki](https://github.com/planning-and-learning/loki) to parse, normalize, and translate PDDL input. The parser is implemented with [Boost](https://www.boost.org/) and provides informative error messages for syntactically invalid input. The normalization pipeline largely follows the approach for classical planning described in Section 4 of [*Concise finite-domain representations for PDDL planning tasks*](https://ai.dmi.unibas.ch/papers/helmert-aij2009.pdf).

- **Memory model**: Tyr keeps every entity it builds (objects, atoms, actions, rules, states) as a record in a store of flat byte buffers that only grow, laid out with [Cista](https://github.com/felixguendling/cista). As in [Cap'n Proto](https://capnproto.org), a record is written through a builder and read in place through a view, with no decoding step. Unlike Cap'n Proto and [Protocol Buffers](https://protobuf.dev), which build self-contained messages, a store keeps each distinct record once and names it by a dense index: a record refers to its children by their indices, so all records form one shared graph, and two records are equal exactly when their indices are. Stores are layered: a layer reads through to its frozen parent without copying it, so multiple tasks share a domain, multiple workers share a task, and a Datalog program refers to its planning task's atoms. Once its buffers have grown, building a record allocates nothing. The [record schema](https://planning-and-learning.github.io/brokkr/schema_rules.html#records) describes the design and the comparison in full.

- **State representation**: Tyr statically analyzes domain and problem files and partitions predicates, functions, and related structures into strongly typed categories such as static, fluent, and derived atoms. This design prevents accidental mixing of conceptually different entities. To represent sequences compactly, Tyr uses tree databases of perfectly balanced binary trees, allowing common subsequences to be shared through shared subtrees. In ground mode, Tyr synthesizes finite-domain variables for fluent atoms, largely following the method described in Section 5 of [*Concise finite-domain representations for PDDL planning tasks*](https://ai.dmi.unibas.ch/papers/helmert-aij2009.pdf), enabling more compact storage when grounding is feasible.

- **Datalog engine**: Tyr implements a semi-naive Datalog engine for lifted successor generation, axiom evaluation, relaxed planning graph heuristics, and task grounding. A rule is grounded by enumerating the k-cliques of a k-partite consistency graph over its parameters' candidate objects (via [vefr](https://github.com/planning-and-learning/vefr)).

- **Ground planning**: For grounded tasks, Tyr uses data structures inspired by [*The Fast Downward Planning System*](https://jair.org/index.php/jair/article/view/10457) to efficiently identify applicable actions in a given state. Grounding often yields substantial performance improvements, although it is not always feasible for large tasks. By default, grounding drops the facts and actions that cannot influence the goal, so ground states lack these facts; `--disable-goal-relevance` (`GroundTaskInstantiationOptions.disable_goal_relevance`) keeps them, e.g., to learn from complete states.

- **Numeric planning**: A state holds the values of its fluent function terms next to its atoms; numeric conditions and effects are evaluated on them, and a node accumulates the total cost, the total time and the metric of its path.

- **Temporal planning**: A state of a temporal task carries a timeline: the durative actions started and not yet ended, each with its duration bounds, the timed effects its start enabled and the variables its over-all condition protects, the timed initial literals still pending, and a simple temporal network over the open actions' starts that bounds when the next happening can occur. A successor starts an action, ends one, or advances to the next timed initial literal; it is applicable only if the network stays consistent and no over-all condition is violated, and open actions that can no longer all end are detected as dead ends. Two states are equal when their facts, numeric values and timelines are.

- **Nature models**: Each kind of uncertainty is an environment over the same successor generator: deterministic, nondeterministic (`oneof`, outcomes without probabilities), probabilistic (outcomes with probabilities), and general (an adversary choosing a distribution and chance choosing an outcome, in any nesting). The steps that close a successor's states under the axioms, check it and store it are shared by all of them.

- **Search and heuristics**: Breadth-first search, eager A*, lazy GBFS, IW and SIW run on the deterministic environment, for ground and lifted tasks alike. A* takes a weight on the heuristic and a bound on the plan cost, for anytime search. The landmark count (as in LAMA) counts the fact landmarks a path still has to reach; it runs in sequential searches. The relaxed planning graph heuristics (h^max, h^add, h^FF) and LM-cut are computed by the Datalog engine; for temporal tasks the relaxed planning graph is built over snap-actions, following POPF and COLIN (Coles et al., ICAPS 2010; JAIR 2012). On ground tasks they keep negated and derived conditions: the relaxation applies the axioms and represents negated atoms by complementary ones (positive normal form). `--disable-positive-normal-form` turns this off; on lifted tasks they ignore these conditions, since the complements do not scale.

- **Parallelism**: Tyr parallelizes at two levels. Within the Datalog engine, evaluation is synchronous and parallel across rules and across the groundings of a rule. In search, workers share the task through layered stores (see the memory model) and either share one concurrent state repository or each own a private one, a state routed by hashing to the worker that owns it, as in HDA*. Parallel A* synchronizes its workers on f-layers by default, every worker finishing the current f-value before any starts the next, or runs them without that barrier.

## Dependencies

Tyr consumes native dependencies from Python packages:

- `pyyggdrasil >= 0.20.0, < 0.21` for shared third-party native dependencies.
- `pyvefr >= 0.10.0, < 0.11` for vefr's graph algorithms (k-clique enumeration in k-partite graphs).
- `pypddl >= 1.21.0, < 1.22` for Loki's PDDL parser library, headers, and CMake package.
- `pypddl-datasets >= 0.0.22, < 0.1` for the PDDL benchmark data used by the C++ tests and benchmarks (resolved from its cache at CMake configure time).

The shared workspace layout, layered install order, and the common
build-from-source and CMake-integration patterns are documented in the
[Planning and Learning build instructions](https://github.com/planning-and-learning/.github/blob/main/profile/README.md#building-from-source);
the sections below cover `tyr`/`pytyr`-specific details.

## Build C++

Install Tyr's native dependency providers into the active Python environment,
then configure CMake with their native prefixes:

```console
python -m pip install 'pyyggdrasil>=0.20.0,<0.21' 'pyvefr>=0.10.0,<0.11' 'pybrokkr>=0.5.1,<0.6' 'pypddl>=1.21.0,<1.22' 'pypddl-datasets>=0.0.24,<0.1'

cmake -S . -B build \
  -DPython_EXECUTABLE="$(python -c 'import sys; print(sys.executable)')"

cmake --build build -j4
```

CMake discovers the installed provider packages automatically: it finds the
build helpers of [brokkr](https://github.com/verdog-ai/brokkr) (`pybrokkr`,
installed with the package), whose `brokkr_find_python_native_prefix` adds
`pyyggdrasil`'s native prefix to `CMAKE_PREFIX_PATH`; `find_package(yggdrasil)`
then resolves the rest of the chain and links against the `yggdrasil::yggdrasil` and
`loki::parsers` targets. To point at different prefixes explicitly:

```console
cmake -S . -B build \
  -DCMAKE_PREFIX_PATH="$(python -m pyyggdrasil --prefix);$(python -m pypddl --prefix)"
```

CMake options:

| Option | Default | Description |
| --- | --- | --- |
| `TYR_BUILD_TESTS` | `OFF` | Build Tyr tests. |
| `TYR_BUILD_EXECUTABLES` | `OFF` | Build Tyr executables. |
| `TYR_BUILD_BENCHMARKS` | `OFF` | Build Tyr benchmark targets. |
| `TYR_BUILD_PYTYR` | `OFF` | Build `pytyr` Python bindings. |
| `TYR_HEADER_INSTANTIATION` | `OFF` | Instantiate templates in in-tree translation units at higher compile-time cost. |
| `TYR_ENABLE_SEMI_NAIVE` | `ON` | Enable semi-naive lifted Datalog evaluation. |
| `TYR_USE_LLD` | `ON` | Use LLVM `lld` with Clang when available. |
| `TYR_ENABLE_LTO` | `ON` | Enable link-time optimization for Release builds. |
| `TYR_PGO` | `OFF` | Profile-guided optimization of Release builds with GCC: `GENERATE` a profile in `TYR_PGO_DIR`, or `USE` it. |
| `TYR_STATE_STRUCTURAL_SHARING` | `ON` | Store ground and lifted states as trees that share structure, inserting a successor as the changes to its parent where possible. `OFF` stores them whole in hash tables. |
| `TYR_STATE_TREE_ARITY` | `4` | Children per node of those trees: a power of two from `2` to `256`. Without effect where `TYR_STATE_STRUCTURAL_SHARING` is `OFF`. |
| `TYR_LIFTED_STATE_ENCODING` | `Dense` | Encoding of a lifted state's fluent facts and derived atoms: `Dense` as bitsets, `Sparse` as lists of the true atoms. Ground states are always dense. |

`Repository(parent_repository=None)` makes a repository layer over `parent_repository` (none: a root).

Single-config CMake builds default to Release. On GCC and Clang, Debug builds
use `-Og` with debug symbols, RelWithDebInfo keeps frame pointers and disables
LTO, and Release LTO uses GCC LTO or Clang ThinLTO. Editable installs and
wheels disable `TYR_USE_LLD` and `TYR_ENABLE_LTO` by default for build
reliability.

Install Tyr from a configured build directory with:

```console
cmake --install build --prefix=<path/to/installation-directory>
```

More detailed Tyr-specific build instructions are available in
[build instructions](https://planning-and-learning.github.io/tyr/build.html).

## Build Python

```console
python -m pip install .[test]
pytest python/tests
```

## CMake Integration

This section covers `pytyr`-specific paths and targets; the general pattern for
consuming the native prefixes from CMake is in the
[common CMake integration instructions](https://github.com/planning-and-learning/.github/blob/main/profile/README.md#cmake-integration).

The Python package `pytyr` installs Tyr's native headers, shared library, and
CMake package config under `pytyr.native_prefix()`. Use `pytyr.cmake_prefix()`
and `pytyr.cmake_dir()` (or `python -m pytyr --prefix` / `--cmake-dir` from the
shell) to locate them. Downstream CMake projects should include the native
prefixes of `pytyr` and its native package dependencies in
`CMAKE_PREFIX_PATH`:

```console
cmake -S . -B build \
  -DCMAKE_PREFIX_PATH="$(python -m pyyggdrasil --prefix);$(python -m pypddl --prefix);$(python -m pytyr --prefix)"
```

Tyr exports the `tyr::core` aggregate target.
