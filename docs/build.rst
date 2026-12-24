Building Tyr
============

Tyr consumes native third-party dependencies from Python packages:

- ``pyyggdrasil>=0.18.0,<0.19`` provides shared libraries, headers, and CMake packages for common native dependencies.
- ``pypddl>=1.19.0,<1.20`` provides Loki's PDDL parser library, headers, and CMake package.
- ``pypddl-datasets>=0.0.22,<0.1`` provides the PDDL benchmark data used by the C++ tests and benchmarks
  (resolved from its cache at CMake configure time).

Requirements
------------

1. CMake 3.21 or newer.
2. Python >= 3.11 with development headers.
3. A C++20 compiler.

Dependency Setup
----------------

Create a virtual environment and install the native dependency providers:

.. code:: console

   uv venv
   uv pip install 'pyyggdrasil>=0.18.0,<0.19' 'pypddl>=1.19.0,<1.20' 'pypddl-datasets>=0.0.22,<0.1'

For plain ``pip``, use:

.. code:: console

   python -m venv .venv
   .venv/bin/python -m pip install --upgrade pip
   .venv/bin/python -m pip install 'pyyggdrasil>=0.18.0,<0.19' 'pypddl>=1.19.0,<1.20' 'pypddl-datasets>=0.0.22,<0.1'

C++ Build
---------

Configure Tyr with the native prefixes from the installed Python packages:

.. code:: console

   cmake -S . -B build \
     -DPython_EXECUTABLE=${PWD}/.venv/bin/python \
     -DCMAKE_PREFIX_PATH="$(.venv/bin/python -c 'import pypddl, pyyggdrasil; print(f"{pypddl.native_prefix()};{pyyggdrasil.native_prefix()}")')"

   cmake --build build -j$(nproc)

Enable optional targets as needed:

.. code:: console

   cmake -S . -B build \
     -DPython_EXECUTABLE=${PWD}/.venv/bin/python \
     -DCMAKE_PREFIX_PATH="$(.venv/bin/python -c 'import pypddl, pyyggdrasil; print(f"{pypddl.native_prefix()};{pyyggdrasil.native_prefix()}")')" \
     -DTYR_BUILD_TESTS=ON \
     -DTYR_BUILD_EXECUTABLES=ON \
     -DTYR_BUILD_BENCHMARKS=ON

Install Tyr from a configured build directory with:

.. code:: console

   cmake --install build --prefix=<path/to/installation-directory>

Python Build
------------

The Python wheel build uses the same dependency providers through ``pyproject.toml``:

.. code:: console

   uv pip install .[test]
   python -m pytest python/tests

With GCC, a profile of typical searches makes tyr about 1.3 times as fast on top of link-time optimization. Build it
with counters, run the training searches, and build it again with their profile:

.. code:: console

   export TYR_ENABLE_LTO=ON TYR_PGO_DIR=${PWD}/build/profile
   TYR_PGO=GENERATE python -m pip install .[test]
   python tools/train_pgo.py
   TYR_PGO=USE python -m pip install --force-reinstall --no-deps .

The installed ``pytyr`` package exposes its native CMake prefix:

.. code:: python

   import pytyr
   print(pytyr.native_prefix())
