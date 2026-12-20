#!/usr/bin/env python3
"""Guard: no private user data may ever be committed (stage 5 §2.3).

Checks git-tracked files (or an explicit file list) against the private_data/
allowlist: only the three .gitkeep placeholders are allowed. Exit code 1 on any
violation so CI and pre-commit hooks can block the commit/push.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

ALLOWED = {
    "private_data/user_notes/.gitkeep",
    "private_data/private_eval/.gitkeep",
    "private_data/private_annotations/.gitkeep",
}


def tracked_files(repo: Path) -> list[str]:
    out = subprocess.check_output(["git", "-C", str(repo), "ls-files"], text=True)
    return [line.strip() for line in out.splitlines() if line.strip()]


def violations(files: list[str]) -> list[str]:
    return [f for f in files
            if f.startswith("private_data/") and f not in ALLOWED]


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Fail if private_data files are tracked")
    parser.add_argument("--repo", default=str(Path(__file__).resolve().parent.parent))
    parser.add_argument("--files", nargs="*", default=None,
                        help="check an explicit file list instead of git ls-files")
    args = parser.parse_args(argv)
    files = args.files if args.files is not None else tracked_files(Path(args.repo))
    bad = violations(files)
    if bad:
        print("PRIVATE DATA LEAK: the following files must never be committed:", file=sys.stderr)
        for f in bad:
            print(f"  {f}", file=sys.stderr)
        return 1
    print("private-data check ok")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
