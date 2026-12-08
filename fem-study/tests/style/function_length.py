import ast


def function_length(function: ast.FunctionDef | ast.AsyncFunctionDef) -> int:
    """How many lines a function spans, from its `def` line to its last line, minus its docstring.

    Decorators aren't counted (the `def` line is the first). Blank lines and comments inside
    the function are. The docstring is left out so that documenting well never costs anything.
    """
    end_line = function.end_lineno if function.end_lineno is not None else function.lineno
    total_lines = end_line - function.lineno + 1

    first_statement = function.body[0]
    has_docstring = (
        isinstance(first_statement, ast.Expr)
        and isinstance(first_statement.value, ast.Constant)
        and isinstance(first_statement.value.value, str)
    )
    if not has_docstring:
        return total_lines

    docstring_end = first_statement.end_lineno or first_statement.lineno
    docstring_lines = docstring_end - first_statement.lineno + 1
    return total_lines - docstring_lines
