from pathlib import Path

# The longest a function may be, in lines, not counting its docstring.
# Style rule 2 in docs/fem-study-style.md.
MAX_FUNCTION_LINES: int = 100

# The fem-study folder, which holds the package and its tests.
PROJECT_ROOT: Path = Path(__file__).resolve().parents[2]

# The package itself: its files hold one function or class each (style rule 1; tests are exempt).
PACKAGE_FOLDER: Path = PROJECT_ROOT / "fem_study"

# The folders whose Python files must keep functions within MAX_FUNCTION_LINES (style rule 2).
CHECKED_FOLDERS: tuple[Path, ...] = (PACKAGE_FOLDER, PROJECT_ROOT / "tests")
