# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only
"""Python bindings of tyr, the planning and Datalog library, and the paths of its native build."""

import pathlib as _pathlib
import tomllib as _tomllib
from importlib import import_module as _import_module
from importlib import metadata as _metadata

# Load native dependency packages before this package loads native extensions.
_import_module("pypddl")
_import_module("pyyggdrasil")
_import_module("pyvefr")

from pytyr import (
    datalog as datalog,
    formalism as formalism,
    planning as planning,
)


def source_version() -> str:
    """Return the version in the nearest pyproject.toml, for source checkouts without installed metadata."""
    for parent in _pathlib.Path(__file__).resolve().parents:
        pyproject = parent / "pyproject.toml"
        if not pyproject.exists():
            continue

        project_version = _tomllib.loads(pyproject.read_text(encoding="utf-8")).get("project", {}).get("version")
        if project_version is not None:
            return project_version

    return "0.0.0"


try:
    __version__ = _metadata.version("pytyr")
except _metadata.PackageNotFoundError:
    __version__ = source_version()


def native_prefix() -> _pathlib.Path:
    """Return the prefix of tyr's bundled native build (headers, libraries, CMake files)."""
    package_dir = _pathlib.Path(__file__).resolve().parent
    native_dir = package_dir / "native"
    if (native_dir / "include" / "tyr").is_dir():
        return native_dir
    for parent in package_dir.parents:
        if (parent / "include" / "tyr").is_dir():
            return parent
    return native_dir


def native_include_dir() -> _pathlib.Path:
    """Return the directory of tyr's C++ headers."""
    return native_prefix() / "include"


def native_lib_dir() -> _pathlib.Path:
    """Return the directory of tyr's native libraries."""
    native_dir = native_prefix()
    for lib_dir_name in ("lib", "lib64"):
        lib_dir = native_dir / lib_dir_name
        if lib_dir.is_dir():
            return lib_dir
    return native_dir / "lib"


def cmake_prefix() -> _pathlib.Path:
    """Return the prefix to put on CMAKE_PREFIX_PATH to find tyr via find_package."""
    return native_prefix()


def cmake_dir() -> _pathlib.Path:
    """Return the directory containing tyrConfig.cmake."""
    prefix = native_prefix()
    for lib_dir_name in ("lib", "lib64"):
        candidate = prefix / lib_dir_name / "cmake" / "tyr"
        if (candidate / "tyrConfig.cmake").is_file():
            return candidate

    message = f"tyrConfig.cmake not found under {prefix}; the installed pytyr is too old or incomplete."
    raise FileNotFoundError(message)
