import ast

from tests.style.function_length import function_length
from tests.style.limits import MAX_FUNCTION_LINES, PROJECT_ROOT
from tests.style.source_files import source_files


def test_every_function_is_at_most_100_lines() -> None:
    """No function is longer than MAX_FUNCTION_LINES, docstring excluded (style rule 2)."""
    too_long: list[str] = []
    for path in source_files():
        tree = ast.parse(path.read_text(encoding="utf-8"))
        for node in ast.walk(tree):
            if isinstance(node, ast.FunctionDef | ast.AsyncFunctionDef):
                length = function_length(node)
                if length > MAX_FUNCTION_LINES:
                    where = f"{path.relative_to(PROJECT_ROOT)}:{node.lineno}"
                    too_long.append(f"{where} {node.name} is {length} lines")

    assert not too_long, "Split these into helper functions:\n" + "\n".join(too_long)
