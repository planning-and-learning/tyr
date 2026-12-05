# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only
"""Each package re-exports every public name of its native module (_pytyr): nothing bound is out of reach."""

from collections.abc import Iterator
from importlib import import_module
from types import ModuleType


def _native_modules(module: ModuleType) -> Iterator[ModuleType]:
    """The native module and its submodules, at any depth."""
    yield module
    for value in vars(module).values():
        if isinstance(value, ModuleType) and value.__name__.startswith(module.__name__ + "."):
            yield from _native_modules(value)


def test_every_package_reexports_its_native_public_names() -> None:
    missing: list[str] = []
    for native in _native_modules(import_module("pytyr._pytyr")):
        package = import_module(native.__name__.replace("._pytyr", "", 1))
        missing.extend(
            f"{package.__name__}.{name}"
            for name, value in vars(native).items()
            if not name.startswith("_") and not isinstance(value, ModuleType) and not hasattr(package, name)
        )
    assert missing == []
