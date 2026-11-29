# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: AGPL-3.0-only

from pathlib import Path

class Fetcher:
    def __call__(self, src_dir: str | Path, eval_dir: str | Path | None = None, merge: bool | None = None) -> None: ...
