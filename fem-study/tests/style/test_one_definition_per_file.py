import ast

from tests.style.limits import PACKAGE_FOLDER, PROJECT_ROOT
from tests.style.source_files import source_files


def test_every_file_holds_at_most_one_function_or_class() -> None:
    """Each package file defines at most one function or class, and none hides another inside it.

    Style rule 1; tests are exempt. Constants files and package markers define none, which is fine.
    A class's own methods are allowed, since a class (rare) is one definition.
    """
    problems: list[str] = []
    for path in source_files():
        if not path.is_relative_to(PACKAGE_FOLDER):
            continue
        tree = ast.parse(path.read_text(encoding="utf-8"))
        name = path.relative_to(PROJECT_ROOT)

        definitions = [
            node.name
            for node in tree.body
            if isinstance(node, ast.FunctionDef | ast.AsyncFunctionDef | ast.ClassDef)
        ]
        if len(definitions) > 1:
            problems.append(f"{name} defines {len(definitions)}: {', '.join(definitions)}")

        for node in tree.body:
            if not isinstance(node, ast.FunctionDef | ast.AsyncFunctionDef):
                continue
            for inner in ast.walk(node):
                if inner is not node and isinstance(inner, ast.FunctionDef | ast.AsyncFunctionDef):
                    problems.append(f"{name}: {node.name} defines {inner.name} inside it")

    assert not problems, "Give each function its own file:\n" + "\n".join(problems)
