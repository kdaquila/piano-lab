from pathlib import Path

from tests.style.limits import CHECKED_FOLDERS


def source_files() -> list[Path]:
    """Every Python file in the package and its tests, sorted, for the style tests to check."""
    files: list[Path] = []
    for folder in CHECKED_FOLDERS:
        files.extend(folder.rglob("*.py"))
    return sorted(files)
