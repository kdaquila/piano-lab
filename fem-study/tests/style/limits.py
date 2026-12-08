from pathlib import Path

# The longest a function may be, in lines, not counting its docstring.
# Style rule 2 in docs/fem-study-style.md.
MAX_FUNCTION_LINES: int = 100

# The fem-study folder, which holds the package and its tests.
PROJECT_ROOT: Path = Path(__file__).resolve().parents[2]

# The folders whose Python files must follow the style rules.
CHECKED_FOLDERS: tuple[Path, ...] = (PROJECT_ROOT / "fem_study", PROJECT_ROOT / "tests")
