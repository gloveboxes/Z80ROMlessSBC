#!/usr/bin/env python3
"""Verify that Codex and Claude consume the Copilot skill tree by symlink."""

import os
from pathlib import Path
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / ".github" / "skills"
ALIASES = (ROOT / ".agents" / "skills", ROOT / ".claude" / "skills")


def git_mode(path: Path) -> str | None:
    relative = path.relative_to(ROOT).as_posix()
    result = subprocess.run(
        ["git", "ls-files", "-s", "--", relative],
        cwd=ROOT,
        check=False,
        capture_output=True,
        text=True,
    )
    if result.returncode != 0 or not result.stdout.strip():
        return None
    return result.stdout.split(maxsplit=1)[0]


def main() -> int:
    errors: list[str] = []
    source = SOURCE.resolve()

    if not SOURCE.is_dir():
        errors.append(f"Copilot skill directory is missing: {SOURCE}")

    for alias in ALIASES:
        name = alias.relative_to(ROOT)
        if not alias.is_symlink():
            errors.append(f"{name} is not a symlink")
        else:
            try:
                target = alias.resolve(strict=True)
            except OSError as exc:
                errors.append(f"{name} cannot be resolved: {exc}")
            else:
                if target != source:
                    errors.append(
                        f"{name} resolves to {target}, expected {source}"
                    )

        if git_mode(alias) != "120000":
            errors.append(f"{name} is not tracked by Git as a symlink")

    if errors:
        print("\n".join(f"ERROR: {error}" for error in errors), file=sys.stderr)
        print("", file=sys.stderr)
        if os.name == "nt":
            print(
                "Enable Windows Developer Mode, then run:\n"
                "  git config --global core.symlinks true\n"
                "Re-clone the repository, or restore the tracked links in a "
                "clean worktree with:\n"
                "  git restore .agents/skills .claude/skills",
                file=sys.stderr,
            )
        else:
            print(
                "Re-clone with symlinks enabled, or restore the tracked links "
                "in a clean worktree with:\n"
                "  git config --local core.symlinks true\n"
                "  git restore .agents/skills .claude/skills",
                file=sys.stderr,
            )
        return 1

    print(
        "Agent skill links are valid: Copilot .github/skills is the source "
        "of truth for Codex and Claude."
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
